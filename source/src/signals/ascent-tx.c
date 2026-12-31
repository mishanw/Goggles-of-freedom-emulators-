/* A made-up fpvOS air unit (5 MHz link, MCS 6) as the radio's 1 ms pieces of samples. Test signal only: nothing is sent.
 * Built with the fpvOS mod's own test transmitter (test/ar8030_burst_test.c, AGPL-3.0-or-later), with real data in place of its random bits.
 * ascent-tx VIDEO.hevc OUT.fiq SNR   SPDX-License-Identifier: AGPL-3.0-or-later */
#define FPVOS_BURST_LIB
#include "ar8030_burst_test_data.c"
#include "fpvos_rx.h"
#include "open8030_mac.h"
static uint8_t white[65536];
static uint16_t crc_skip(const uint8_t *d, size_t n) { uint8_t t[64]; memcpy(t, d, n); t[2] = t[3] = 0; return open8030_crc16(t, n); }
typedef struct { uint8_t *d; size_t n, cap; } buf;
static void put(buf *b, const void *p, size_t n) { if (b->n + n > b->cap) b->d = realloc(b->d, b->cap = (b->n + n) * 2); memcpy(b->d + b->n, p, n); b->n += n; }
static void record(buf *o, const uint8_t *pay, size_t n, int pic, int w, int h) {
    uint8_t r[48] = { 0x80 }; for (int i = 0; i < 4; i++) r[4 + i] = (uint8_t)(n >> 8 * i);
    r[9] = 60; r[12] = (uint8_t)pic; r[13] = (uint8_t)(pic >> 8); r[14] = (uint8_t)w; r[15] = (uint8_t)(w >> 8); r[16] = (uint8_t)h; r[17] = (uint8_t)(h >> 8);
    r[31] = 6; r[32] = 0x40; /* one slice, the last */ r[42] = 6; r[43] = 2;
    uint32_t x = 0; for (size_t i = 0; i < n; i++) x ^= (uint32_t)pay[i] << (i < (n & ~(size_t)3) ? 8 * (i & 3) : 0); for (int i = 0; i < 4; i++) r[44 + i] = (uint8_t)(x >> 8 * i);
    unsigned s = 0; for (int i = 2; i < 42; i++) s += r[i]; r[1] = (uint8_t)s;
    put(o, "\0\0\1", 3); put(o, r, 48); put(o, pay, n); put(o, "\xee\x29\x55\x9f", 4);
}
int main(int c, char **v) {
    if (c < 4) return 2;
    FILE *f = fopen(v[1], "rb"); static uint8_t in[8 << 20]; size_t n = fread(in, 1, sizeof in, f); fclose(f); const double snr = atof(v[3]);
    buf s = { 0 }; int pic = 1; size_t from = 0; int has = 0;                       /* pictures: cut before the first slice's parameter sets */
    for (size_t i = 0; i + 6 <= n; i++) if (i + 6 == n || (!in[i] && !in[i + 1] && in[i + 2] == 1)) {
        if (i + 6 == n) { record(&s, in + from, n - from, pic++, 1280, 720); break; }
        const int t = in[i + 3] >> 1 & 63, first = t < 32 && in[i + 5] >> 7; if (has && (first || t >= 32) && !(t == 40)) { size_t e = i && !in[i - 1] ? i - 1 : i; record(&s, in + from, e - from, pic++, 1280, 720); from = e; has = 0; } if (t < 32) has = 1; }
    fprintf(stderr, "%d pictures, %zu bytes\n", pic - 1, s.n); record(&s, in, 0, pic, 1280, 720);
    static ar8030_burst_tables t; if (ar8030_burst_tables_make(&t, 1)) return 1;
    ar8030_data_scrambler(white, sizeof white);
    const int mcs = 6, pairs = (int)fpvos_burst_pairs((uint32_t)rate_of(mcs), 1), words = 2 * pairs, k = 1152; const size_t bytes = (size_t)words * k / 8, part = bytes / 2, body = part - 7, room = 2 * body - 12;
    fprintf(stderr, "%d words a half burst, %zu bytes of video in it\n", words, room);
    static ar8030_cf air[LEN]; static uint8_t sent[AR8030_BURST_WORDS * 2][L], zero[1024]; const size_t bursts = s.n / (2 * room) + 1 + 12, lead = c == 5 && !strcmp(v[4], "--short-preamble") ? 2 : 6;
    const double cyc = 5633.95 * 15.36; const size_t total = (size_t)((bursts + 1) * cyc) / 15360 * 15360 + 15360 * 6; float (*x)[2] = calloc(total, sizeof *x); size_t at = 0; uint8_t seq = 0;
    ar8030_cf *b56 = calloc(LEN, sizeof *b56); ar8030_ci16 *b15 = calloc(LEN * 3, sizeof *b15);
    for (size_t b = 0; b < bursts; b++) {
        for (int half = 0; half < 2; half++) {
            uint8_t raw[8192] = { 0 }, m[8192] = { 0 }; size_t take = b < lead ? 0 : s.n - at < room ? s.n - at : room; const int cnt = take > 0; const size_t hd = cnt ? 12 : 8;
            m[0] = 0x58; m[4] = seq++; m[7] = (uint8_t)cnt; if (cnt) { uint32_t d = (uint32_t)take << 12 | 4u; for (int i = 0; i < 4; i++) m[8 + i] = (uint8_t)(d >> 8 * i); }
            const uint16_t q = crc_skip(m, hd); m[2] = (uint8_t)q; m[3] = (uint8_t)(q >> 8); memcpy(m + hd, s.d + at, take); at += take; const size_t len = hd + take;
            for (int p = 0; p < 2; p++) { uint8_t *z = raw + (size_t)p * part; if (!p) z[0] = (uint8_t)(len >> 8), z[1] = (uint8_t)len; memcpy(z + 5, m + (size_t)p * body, body); const uint16_t r = open8030_crc16(z, part - 2); z[part - 2] = (uint8_t)(r >> 8); z[part - 1] = (uint8_t)r; }
            for (int w = 0; w < words; w++) for (int i = 0; i < k; i++) { const size_t j = (size_t)w * k + i; sent[half * words + w][i] = (raw[j / 8] >> (7 - j % 8) & 1) ^ white[j]; }
        }
        g_given = 1; const int len = burst_test_air(&t, mcs, b < lead ? 0 : 0, 0, (uint32_t)b + 1, air, sent);
        /* 11.2 MS/s to 5.6, then to 15.36 */
        ar8030_resampler d2, up; ar8030_resampler_init(&d2, 96, 70, 32);
        double pw = 0; for (int i = LEAD; i < LEAD + 27 * t.symbol; i++) pw += air[i].re * air[i].re + air[i].im * air[i].im; pw = sqrt(pw / (27 * t.symbol));
        size_t g = ar8030_resample_cf_to_ci16(&d2, air + LEAD - 512, (size_t)(27 * t.symbol + 1024), b15, LEN * 3, (float)(400.0 / pw)); ar8030_resampler_free(&d2); (void)up; (void)len;
        /* the ~1010 samples in front: the beginning of the burst again, so that its power starts where a real one's does */
        const size_t pos = 20000 + (size_t)llround(b * cyc), pre = 1010 * 96 / 35;
        for (size_t i = 0; i < pre; i++) x[pos - pre + i][0] += b15[2000 + i].i, x[pos - pre + i][1] += b15[2000 + i].q;
        for (size_t i = 0; i < g; i++) x[pos + i][0] += b15[i].i, x[pos + i][1] += b15[i].q;
    }
    if (at < s.n) fprintf(stderr, "not all sent\n");
    const double hiss = 400 * pow(10, -snr / 20) / sqrt(2) * sqrt(15.36 / 4.85); f = fopen(v[2], "wb"); static uint8_t slot[S2_FIQ_SLOT_BYTES]; static ar8030_ci16 y[15360];
    for (size_t q = 0; q < total / 15360; q++) {
        for (int i = 0; i < 15360; i++) { const size_t j = q * 15360 + i; const double a = -2 * PI_D * fmod(480062.5 / 15.36e6 * j, 1); const double p = x[j][0] + hiss * noise(), r = x[j][1] + hiss * noise(); y[i] = (ar8030_ci16){ (int16_t)lround(p * cos(a) - r * sin(a)), (int16_t)lround(p * sin(a) + r * cos(a)) }; }
        fpvos_rx_pack_slot(slot, (uint32_t)q + 1, ar8030_ticks_to_bb28((int64_t)(q + 1) * AR8030_BB28_TICKS_PER_SF + 12345), 0, y); fwrite(slot, 1, sizeof slot, f); }
    fclose(f); fprintf(stderr, "%zu bursts, %zu ms\n", bursts, total / 15360); (void)zero; return 0;
}
