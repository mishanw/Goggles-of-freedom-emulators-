/* A made-up OpenIPC air unit as Falcon's air side sends it: H.265 in falcon-link blocks (Reed-Solomon 30 of 35), each packet of at most 5 of them a 10 MHz 802.11n burst, 15.36 million samples a second.
 * Test signal only: it writes samples to a file or pipe, nothing is sent.   openipc-tx VIDEO.hevc OUT [-m MCS] [-s SECONDS, 0 = for ever] [-w WIDTH] | openipc-tx VIDEO.hevc OUT.flc -flc
 * OUT: 64 bytes FIQ1 header, then I and Q as signed bytes, one antenna. Uses falcon-link (github.com/djedenn/Tinkerglass-Mod-Falcon, third_party/falcon-link, GPL-2.0); the modulator is written from the 802.11 standard.   SPDX-License-Identifier: GPL-2.0-only */
#include "falcon_link.h"
#include <complex.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
typedef float complex cf;
static int mcs = 2; static FILE *out; static double t_out; static uint64_t sent; static int flc, K = 30, N = 35; static uint32_t recs;
static const int NBPSC[8] = { 1, 2, 2, 4, 4, 6, 6, 6 }, NUM[8] = { 1, 1, 3, 1, 3, 2, 3, 5 }, DEN[8] = { 2, 2, 4, 2, 4, 3, 4, 6 };
/* ---- samples: 10 -> 15.36 million a second, a filter of 24 taps in 192 phases ---- */
enum { T = 24 }; static float fir[192][T];
static void fir_make(void) { for (int p = 0; p < 192; p++) { double s = 0; for (int k = 0; k < T; k++) { double x = k - (T / 2 - 1) - p / 192.0, w = .5 + .5 * cos(M_PI * x / (T / 2 + .5)), v = fabs(x) < 1e-9 ? 1 : sin(M_PI * x) / (M_PI * x); s += fir[p][k] = (float)(v * w); } for (int k = 0; k < T; k++) fir[p][k] /= (float)s; } }
static void quiet(size_t n) { static const char z[8192]; sent += n; for (n *= 2; n; ) { size_t k = n < sizeof z ? n : sizeof z; if (fwrite(z, 1, k, out) != k) exit(0); n -= k; } }
static signed char i8(float v) { long r = lrintf(v * 34); return (signed char)(r > 127 ? 127 : r < -127 ? -127 : r); }
static unsigned dice(void) { static uint32_t r = 1; r = r * 1664525u + 1013904223u; return r >> 12; }
static void air(const cf *x, int n) {        /* begins anywhere between two samples, as a real one does */
    static signed char b[1 << 17]; int o = 0; const int64_t p0 = dice() % 192;
    for (int64_t i = 0;; i++) { const int64_t at = i * 125 + p0; const int m = (int)(at / 192), p = (int)(at % 192); if (m >= n + T / 2) break; cf s = 0; for (int k = 0; k < T; k++) { int j = m + k - (T / 2 - 1); if (j >= 0 && j < n) s += x[j] * fir[p][k]; } b[o++] = i8(crealf(s)); b[o++] = i8(cimagf(s)); }
    if (fwrite(b, 1, (size_t)o, out) != (size_t)o) exit(0); sent += (unsigned)o / 2;
}
/* ---- 802.11n, mixed format, one stream ---- */
static cf rot[64]; static cf burst[1 << 16]; static int nb;
static const char LTF[] = "++--++-+-++++++--++-+-++++0+--++-+-+-----++--+-+-++++";        /* -26..26 */
static const int PIL[4] = { -21, -7, 7, 21 };
static int pol(int n) { static signed char p[127]; if (!p[0]) { unsigned r = 0x7f; for (int i = 0; i < 127; i++) { unsigned b = (r >> 6 ^ r >> 3) & 1; r = (r << 1 | b) & 0x7f; p[i] = b ? -1 : 1; } } return p[n % 127]; }
static void sym(const cf *f, int cp, int n) { cf t[64]; for (int i = 0; i < 64; i++) { cf s = 0; for (int k = -32; k < 32; k++) if (f[k + 32] != 0) s += f[k + 32] * rot[(k * i) & 63]; t[i] = s / 8; } for (int i = -cp; i < n; i++) burst[nb++] = t[i & 63]; }
static int conv(const uint8_t *in, int n, uint8_t *o, int num, int den) {
    unsigned r = 0; int c = 0; const int per = num;            /* 1/2: all; 3/4: A1 B1 A2 B3; 2/3: A1 B1 A2; 5/6: A1 B1 A2 B3 A4 B5 */
    for (int i = 0; i < n; i++) { r = (r << 1 | in[i]) & 0x7f; const uint8_t a = (uint8_t)__builtin_parity(r & 0x6d), b = (uint8_t)__builtin_parity(r & 0x4f); const int q = i % per; if (den == 2) { o[c++] = a; o[c++] = b; } else { if (!q || q & 1) o[c++] = a; if (!q || !(q & 1)) o[c++] = b; } }
    return c;
}
static void leave(const uint8_t *in, uint8_t *o, int cbps, int bpsc, int col) { const int row = cbps / col, s = bpsc / 2 > 1 ? bpsc / 2 : 1; for (int k = 0; k < cbps; k++) { int i = row * (k % col) + k / col, j = s * (i / s) + (i + cbps - col * i / cbps) % s; o[j] = in[k]; } }
static float pam(const uint8_t *b, int n) { if (n == 1) return b[0] ? 1 : -1; int v = 0, g = 0; for (int i = 0; i < n; i++) { g ^= b[i]; v = v << 1 | g; } return (float)(2 * v - (1 << n) + 1); }
static void data(const uint8_t *b, int bpsc, int ht, cf bpsk, int pp, int m) {
    cf f[64] = { 0 }; static const signed char PSI[4] = { 1, 1, 1, -1 }; const int edge = ht ? 28 : 26; const float nrm = bpsc == 1 ? 1 : bpsc == 2 ? sqrtf(.5f) : bpsc == 4 ? sqrtf(.1f) : sqrtf(1 / 42.f); int d = 0;
    for (int k = -edge; k <= edge; k++) if (k && abs(k) != 7 && abs(k) != 21) { f[k + 32] = bpsc == 1 ? (b[d] ? bpsk : -bpsk) : nrm * (pam(b + d, bpsc / 2) + I * pam(b + d + bpsc / 2, bpsc / 2)); d += bpsc; }
    for (int i = 0; i < 4; i++) f[PIL[i] + 32] = pol(pp) * PSI[(i + m) & 3];
    sym(f, 16, 64);
}
static void packet(const uint8_t *body, int len) {              /* the bytes of one packet, with header and check sum */
    static uint8_t p[2048], bit[20000], cod[40000], il[512]; static unsigned seq; const int n = 24 + len + 4; uint32_t crc = ~0u;
    static const uint8_t H[22] = { 8, 0, 0, 0, 255, 255, 255, 255, 255, 255, 0x57, 0x42, 0x46, 0x41, 0x4c, 2, 0x57, 0x42, 0x46, 0x41, 0x4c, 2 };
    memcpy(p, H, 22); p[22] = (uint8_t)(seq << 4); p[23] = (uint8_t)(seq >> 4); memcpy(p + 24, body, (size_t)len);
    for (int i = 0; i < n - 4; i++) { crc ^= p[i]; for (int k = 0; k < 8; k++) crc = crc >> 1 ^ (crc & 1 ? 0xedb88320u : 0); }
    crc = ~crc; for (int i = 0; i < 4; i++) p[n - 4 + i] = (uint8_t)(crc >> 8 * i);
    const int bpsc = NBPSC[mcs], cbps = 52 * bpsc, dbps = cbps * NUM[mcs] / DEN[mcs], syms = (16 + 8 * n + 6 + dbps - 1) / dbps;
    cf f[64] = { 0 }; nb = 0; static const signed char S[12] = { 1, -1, 1, -1, -1, 1, -1, -1, 1, 1, 1, 1 }; for (int i = 0; i < 12; i++) f[(i < 6 ? -24 + 4 * i : 4 * i - 20) + 32] = S[i] * sqrtf(13 / 6.f) * (1 + I);
    sym(f, 0, 160); cf g[64] = { 0 }; for (int k = -26; k <= 26; k++) g[k + 32] = LTF[k + 26] == '0' ? 0 : LTF[k + 26] == '+' ? 1 : -1; sym(g, 32, 128);
    uint8_t s[48] = { 1, 0, 1, 1 }; const int l = (2 + syms) * 3 > 4095 ? 4095 : (2 + syms) * 3; int par = 1; for (int i = 0; i < 12; i++) par ^= s[5 + i] = l >> i & 1; s[17] = (uint8_t)par;
    conv(s, 24, cod, 1, 2); leave(cod, il, 48, 1, 16); data(il, 1, 0, 1, 0, 0);
    memset(s, 0, sizeof s); for (int i = 0; i < 7; i++) s[i] = mcs >> i & 1; for (int i = 0; i < 16; i++) s[8 + i] = n >> i & 1; s[24] = s[25] = s[26] = 1;
    unsigned c = 0xff; for (int i = 0; i < 34; i++) { unsigned b = (c >> 7 ^ s[i]) & 1; c = (c << 1 & 0xff) ^ (b ? 7 : 0); } for (int i = 0; i < 8; i++) s[34 + i] = (uint8_t)(~c >> (7 - i) & 1);
    conv(s, 48, cod, 1, 2); for (int i = 0; i < 2; i++) { leave(cod + 48 * i, il, 48, 1, 16); data(il, 1, 0, I, 1 + i, 0); }
    sym(f, 16, 64); g[4] = g[5] = 1; g[59] = g[60] = -1; sym(g, 16, 64);
    unsigned r = 0x13 + seq * 7 % 100; const int bits = syms * dbps; seq++;
    for (int i = 0; i < bits; i++) { const unsigned b = (r >> 6 ^ r >> 3) & 1; r = (r << 1 | b) & 0x7f; const int q = i - 16; bit[i] = (uint8_t)(b ^ (q >= 0 && q < 8 * n ? p[q >> 3] >> (q & 7) & 1 : 0)); if (q >= 8 * n && q < 8 * n + 6) bit[i] = 0; }
    conv(bit, bits, cod, NUM[mcs], DEN[mcs]); for (int m = 0; m < syms; m++) { leave(cod + m * cbps, il, cbps, bpsc, 13); data(il, bpsc, 1, 0, 3 + m, m); }
    air(burst, nb); quiet(600 + dice() % 64);
}
static void be32(uint32_t v) { const uint8_t b[4] = { (uint8_t)(v >> 24), (uint8_t)(v >> 16), (uint8_t)(v >> 8), (uint8_t)v }; fwrite(b, 1, 4, out); }
static void blocks(uint8_t stream, int idr, const uint8_t *d, size_t n) {
    static uint32_t id[3]; uint8_t sb[FALCON_FEC_MAX_N * FALCON_SUBBLOCK_SIZE]; const size_t most = (size_t)K * FALCON_PAYLOAD_SIZE;
    for (size_t at = 0; at < n; at += most) {
        const size_t take = n - at < most ? n - at : most; const uint8_t fl = stream ? FALCON_FLAG_TELEMETRY : (uint8_t)((at ? 0 : FALCON_FLAG_SOF) | (at + take == n ? FALCON_FLAG_EOF : 0) | (idr ? FALCON_FLAG_IDR : 0));
        const int k = falcon_block_encode(id[stream]++, stream, fl, (uint8_t)K, (uint8_t)N, 0, d + at, take, sb, FALCON_FEC_MAX_N); if (k < 0) { fprintf(stderr, "a block could not be made\n"); exit(1); }
        for (int i = 0; i < k; i += 5) { const int m = (k - i < 5 ? k - i : 5) * 256; if (flc) { be32((uint32_t)m); be32((uint32_t)t_out); fwrite(sb + i * 256, 1, (size_t)m, out); recs++; } else packet(sb + i * 256, m); }
    }
}
int main(int c, char **v) {
    double seconds = 0; if (c < 3) return 2; for (int i = 3; i < c; i++) if (!strcmp(v[i], "-flc")) flc = 1; else if (!strcmp(v[i], "-m") && i + 1 < c) mcs = atoi(v[++i]) & 7; else if (!strcmp(v[i], "-s") && i + 1 < c) seconds = atof(v[++i]);
    static uint8_t in[8 << 20]; FILE *f = fopen(v[1], "rb"); if (!f) { perror(v[1]); return 1; } size_t n = fread(in, 1, sizeof in - 8, f); fclose(f); if (!(out = fopen(v[2], "wb"))) { perror(v[2]); return 1; }
    fir_make(); for (int i = 0; i < 64; i++) rot[i] = cexpf(I * 2 * (float)M_PI * (float)i / 64);
    static struct { size_t at, len; int idr, first; } sl[20000]; int ns = 0; size_t from = 0;       /* pieces: parameter sets and the slice after them */
    for (size_t i = 0; i + 3 < n; i++) if (!in[i] && !in[i + 1] && in[i + 2] == 1) {
        const int t = in[i + 3] >> 1 & 63; size_t e = i + 3; if (t > 31) { i += 3; continue; }
        while (e + 3 < n && (in[e] || in[e + 1] || in[e + 2] != 1)) e++; if (e + 3 >= n) e = n; else if (!in[e - 1]) e--;
        if (ns < 20000) { sl[ns].at = from; sl[ns].len = e - from; sl[ns].idr = t == 19 || t == 20; sl[ns].first = in[i + 5] >> 7; ns++; } from = e; i = e - 1;
    }
    if (!ns || !sl[0].idr) { fprintf(stderr, "the video must begin with a key picture (IDR)\n"); return 1; }
    if (flc) { fwrite("FLC2\0\1\0\0\0\0\0\0\0\0\0\0", 1, 16, out); }
    else { uint8_t h[64] = "FIQ1\1\0\100"; const uint32_t r = 15360000, m = 5745; memcpy(h + 8, &r, 4); memcpy(h + 12, &m, 4); h[16] = 4; h[17] = 1; h[18] = 1; h[19] = 3; fwrite(h, 1, 64, out); quiet(15360); }
    for (uint64_t pic = 0;;) {
        for (int i = 0; i < ns; i++) {
            if (sl[i].first) {
                const uint64_t due = 15360 + pic * 256000; if (!flc && sent < due) quiet(due - sent); t_out = (double)pic * 1000 / 60; if (!flc && seconds > 0 && t_out >= seconds * 1000) goto end;
                if (pic % 6 == 0) { falcon_telemetry_t t = { .magic = FALCON_TELEM_MAGIC, .frame_type = 1, .tx_power = 20, .mcs = (uint8_t)mcs, .bw_mhz = 10, .channel = 149, .fec_k = (uint8_t)K, .fec_n = (uint8_t)N, .soc_temp_c_x10 = 550, .fps_x10 = 600, .vbat_dv = 160, .bitrate_kbps = (uint32_t)(n * 8 * 60 / (unsigned)ns / 1000), .uptime_s = (uint32_t)(pic / 60) }; uint8_t b[242]; int k = falcon_telemetry_encode(&t, b, sizeof b); if (k > 0) blocks(1, 0, b, (size_t)k); }
                pic++;
            }
            blocks(0, sl[i].idr, in + sl[i].at, sl[i].len);
        }
        if (flc) break;
    }
end:
    if (flc) { fseek(out, 8, SEEK_SET); be32(recs); } fclose(out); fprintf(stderr, "%d slices, %u packets\n", ns, recs); return 0;
}
