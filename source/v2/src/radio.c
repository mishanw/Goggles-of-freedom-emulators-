/* The pretend radio of the FPV Goggles V2. As on the real ones, a program finds the raw signal in a ring in memory: three parts of 1 ms, 30.72 million pairs of 16-bit numbers a second,
 * at 0xFAD76780 (first antenna) and 0xFADD0780 (second). The places, the timing and the command 0x41 are those that Tinker V2 uses. No DJI code; what else the real radio does is not known to us.
 * Transmitters: a PAL test picture on 5732 MHz (R3), an NTSC one on 5880 MHz (R7, F8), and files radio-FREQUENCY.cs16 from the folder "files" (pairs of 16-bit numbers, 15.36 million a second). */
#define _GNU_SOURCE
#include "../../src/gfx.h"
#include <dirent.h>
#include <errno.h>
#include <fcntl.h>
#include <math.h>
#include <poll.h>
#include <pthread.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sched.h>
#include <sys/mman.h>
#include <sys/stat.h>
#include <time.h>
#include <unistd.h>
#define SLOT 30720
#define FS 30.72                                           /* MHz */
typedef struct { int mhz; uint32_t n; uint16_t *ph; } tx_t;       /* ph: phase in the upper 12 bits, strength in the lower 4 */
static tx_t T[16]; static volatile int nt; static int16_t C[4097], *noise; enum { NN = 64 * SLOT };
static volatile int tuned, on; static volatile uint32_t *dtcm; static uint8_t *ring;
static void say(const char *f, ...) { char b[300]; int n = sprintf(b, "<4>g3: radio: "); va_list a; va_start(a, f); n += vsnprintf(b + n, sizeof b - 20, f, a); va_end(a); b[n++] = '\n'; int k = open("/dev/kmsg", O_WRONLY | O_CLOEXEC); if (k >= 0) { (void)!write(k, b, (size_t)n); close(k); } }
static uint32_t rnd(void) { static uint32_t s = 2463534242u; s ^= s << 13; s ^= s >> 17; s ^= s << 5; return s; }
static inline int cosi(uint32_t p) { return C[(p >> 4) & 4095]; }        /* 2000 * cos, p: 65536 is one turn */

/* a colour picture as a television signal, frequency modulated */
static void card(cv_t *c, int ntsc, int mhz) {
    static const uint32_t col[8] = { 0xffebebeb, 0xffebeb10, 0xff10ebeb, 0xff10eb10, 0xffeb10eb, 0xffeb1010, 0xff1010eb, 0xff101010 }; const int w = c->w, h = c->h; char t[64];
    for (int y = 0; y < h; y++) for (int x = 0; x < w; x++) c->p[y * w + x] = x % 48 < 2 || y % 48 < 2 ? 0xff969696u : 0xff3c3c42u;
    for (int y = h / 2 - 70; y < h / 2 + 30; y++) for (int x = 96; x < 672; x++) c->p[y * w + x] = col[(x - 96) / 72];
    for (int y = h / 2 + 34; y < h / 2 + 80; y++) for (int x = 96; x < 672; x++) c->p[y * w + x] = 0xff000000u | (uint32_t)((x - 96) / 36 * 17) * 0x10101u;
    g_box(c, 214, 56, 340, 60, 10, 0xff141418u); g_mid(c, &F25, 384, 60, "EMULATOR TEST PICTURE", 0xffffffffu); g_mid(c, &F17, 384, 90, "made up, no real camera", 0xffffcc00u);
    snprintf(t, sizeof t, "%s   %d MHz", ntsc ? "NTSC" : "PAL", mhz); g_box(c, 254, h - 110, 260, 48, 10, 0xff141418u); g_mid(c, &F25, 384, h - 100, t, 0xffffffffu);
}
static void make(tx_t *t, int ntsc, int mhz) {
    enum { W = 768 }; const int lines = ntsc ? 525 : 625, rows = ntsc ? 240 : 288, frames = ntsc ? 2 : 4; const double L = ntsc ? FS * 1000 * 1001 / 15750.0 : FS * 64;       /* samples a line */
    cv_t c = { malloc((size_t)W * (size_t)rows * 8), W, rows * 2 }; card(&c, ntsc, mhz); const uint32_t n = (uint32_t)(L * lines * frames + .5); uint16_t *ph = malloc((size_t)n * 2);
    const float us = (float)FS, sync = ntsc ? -.4f : -3 / 7.f, x0 = (ntsc ? 9.4f : 10.5f) * us, aw = (ntsc ? 52.6f : 52.f) * us, half = (float)L / 2, eq = 2.35f * us, broad = half - 4.7f * us;
    static float Y[W], U[W], V[W], u1[W], v1[W], v[2100]; float f = 0; double err = 0, tot = 0;
    const float black = -1.0625f, span = 3.172f;           /* MHz from the channel's middle, as a real transmitter was measured by Tinker V2's author */
    const uint32_t sc = (uint32_t)((ntsc ? 227.5 : 283.75) / L * 4294967296.0 + .5);
    /* the middle of the whole loop has to come out at a whole number of turns, or the loop's end would tick */
    for (int pass = 0; pass < 2; pass++) { double turns = 0, adj = pass ? err / n : 0; double acc = 0;
        for (int l = 0; l < lines * frames; l++) {
            const uint32_t a = (uint32_t)ceil(l * L - 1e-6), b = (uint32_t)ceil((l + 1) * L - 1e-6); const float d0 = (float)(a - l * L); const int fl = l % lines + 1, m = (int)(b < n ? b - a : n - a);
            /* what the two halves of the line hold: 0 a normal line, 1 short pulse, 2 long pulse */
            int k0 = 0, k1 = 0, row = -1;
            if (ntsc) { if (fl <= 3 || (fl >= 7 && fl <= 9)) k0 = k1 = 1; else if (fl <= 6) k0 = k1 = 2; else if (fl == 263) k1 = 1; else if (fl == 264 || fl == 265 || fl == 270 || fl == 271) k0 = k1 = 1; else if (fl == 266) k0 = 1, k1 = 2; else if (fl == 267 || fl == 268) k0 = k1 = 2; else if (fl == 269) k0 = 2, k1 = 1;
                if (fl >= 23 && fl < 263) row = 2 * (fl - 23); else if (fl >= 286) row = 2 * (fl - 286) + 1; }
            else { if (fl <= 2 || fl == 314 || fl == 315) k0 = k1 = 2; else if (fl == 3) k0 = 2, k1 = 1; else if (fl == 313) k0 = 1, k1 = 2; else if (fl == 4 || fl == 5 || (fl >= 311 && fl <= 312) || fl == 316 || fl == 317 || fl >= 624) k0 = k1 = 1; else if (fl == 318) k0 = 1; else if (fl == 623) k1 = 1;
                if (fl >= 23 && fl < 311) row = 2 * (fl - 23); else if (fl >= 336 && fl < 624) row = 2 * (fl - 336) + 1; }
            if (row >= 2 * rows) row = -1;
            const float sw = ntsc || !(l & 1) ? 1 : -1;
            if (row >= 0) { const uint32_t *p = c.p + row * W; for (int x = 0; x < W; x++) { float r = (float)(p[x] >> 16 & 255) / 255, g = (float)(p[x] >> 8 & 255) / 255, q = (float)(p[x] & 255) / 255; Y[x] = .299f * r + .587f * g + .114f * q; U[x] = .492f * (q - Y[x]); V[x] = .877f * (r - Y[x]); }
                for (int x = 0; x < W; x++) { float su = 0, sv = 0; for (int k = -5; k <= 5; k++) { int z = x + k < 0 ? 0 : x + k >= W ? W - 1 : x + k; su += U[z]; sv += V[z]; } u1[x] = su / 11; v1[x] = sv / 11; } }
            const int burst = ntsc ? (fl > 9 && fl < 263) || fl > 272 : (fl > 6 && fl < 310) || (fl > 319 && fl < 623); uint32_t w0 = (uint32_t)(((uint64_t)a * sc)); const float cb = ntsc ? -1 : cosf(2.3561945f), sb = ntsc ? 0 : sw * sinf(2.3561945f);
            for (int i = 0; i < m; i++, w0 += sc) {
                const float x = d0 + (float)i; float s = 0; const int h2 = x >= half, kind = h2 ? k1 : k0; const float xh = h2 ? x - half : x;
                if (kind) s = xh < (kind == 1 ? eq : broad) ? sync : 0;
                else if (!h2 && x < 4.7f * us) s = sync;
                else { const uint32_t q = w0 >> 16; if (burst && x > 5.6f * us && x < 7.9f * us) s = .15f / 2000 * ((float)cosi(q - 16384) * cb + (float)cosi(q) * sb);
                    else if (row >= 0 && x >= x0 && x < x0 + aw) { const int px = (int)((x - x0) / aw * W); s = Y[px] + (u1[px] * (float)cosi(q - 16384) + sw * v1[px] * (float)cosi(q)) / 2000; } }
                v[i] = s; }
            for (int i = 0; i < m; i++) { f += (v[i] - f) * .5f; double st = (black + span * f) / FS + adj; turns += st; if (pass) { acc += st; acc -= (int)acc; ph[a + (uint32_t)i] = (uint16_t)((uint32_t)(int32_t)(acc * 65536) | 15); } }
        }
        if (!pass) { tot = turns; err = floor(tot + .5) - tot; }
    }
    free(c.p); t->mhz = mhz; t->n = n; t->ph = ph;
}
static void *load(void *x) {
    (void)x; DIR *d = opendir("/tmp/inbox"); struct dirent *e; int m; char end[8];
    while (d && (e = readdir(d)) && nt < 12) if (sscanf(e->d_name, "radio-%d.%7s", &m, end) == 2 && !strcmp(end, "cs16")) {
        char p[300]; snprintf(p, sizeof p, "/tmp/inbox/%s", e->d_name); int f = open(p, O_RDONLY); struct stat st; if (f < 0 || fstat(f, &st)) continue; size_t n = (size_t)st.st_size / 4; if (n > 30720000) n = 30720000; if (n < 15360) { say("%s is too short", e->d_name); close(f); continue; }
        const int16_t *s = mmap(0, n * 4, PROT_READ, MAP_PRIVATE, f, 0); uint16_t *o = malloc(n * 4); if (s == MAP_FAILED || !o) { say("%s: not enough memory", e->d_name); close(f); continue; }
        float top = 1; for (size_t i = 0; i < n; i += 7) { float q = (float)s[2 * i] * s[2 * i] + (float)s[2 * i + 1] * s[2 * i + 1]; if (q > top) top = q; } top = 16 / sqrtf(top);
        for (size_t i = 0; i < n; i++) { const size_t j = i + 1 < n ? i + 1 : 0; for (int k = 0; k < 2; k++) { const float x = k ? (float)(s[2 * i] + s[2 * j]) / 2 : s[2 * i], y = k ? (float)(s[2 * i + 1] + s[2 * j + 1]) / 2 : s[2 * i + 1]; int a = (int)(sqrtf(x * x + y * y) * top) - 1; a = a < 0 ? 0 : a > 15 ? 15 : a; o[2 * i + (size_t)k] = (uint16_t)(((uint32_t)(int32_t)(atan2f(y, x) * 10430.378f) & 0xfff0) | (uint32_t)a); } }
        T[nt] = (tx_t){ m, (uint32_t)n * 2, o }; __sync_synchronize(); nt++; say("transmitter on %d MHz: %s, %.2f s", m, e->d_name, (double)n / 15.36e6); munmap((void *)(uintptr_t)s, n * 4); close(f); }
    if (d) closedir(d);
    for (int i = 0; i < 2; i++) { int f = i ? 5880 : 5732, k; for (k = 0; k < nt && abs(T[k].mhz - f) > 15; k++) { } if (k < nt) continue; make(&T[nt], i, f); __sync_synchronize(); nt++; say("transmitter on %d MHz: test picture, %s", f, i ? "NTSC" : "PAL"); }
    return 0;
}
/* 1 ms of what the antenna hears on the tuned frequency. It has to be made in much less than 1 ms on a processor that is itself made up, so a sample is one look into a table, plus noise. */
static uint32_t TAB[65536];                                /* for each phase and strength: the pair of numbers */
/* Once a frequency stays the same, a second thread works out the whole loop for it, and then a sample is only one addition. That leaves the processor to the mod.
 * STATE 0: nothing there, 1: the second thread writes, 2: ready for the first one to read */
static volatile int STATE, cached; static uint32_t *LOOP; static uint32_t room, looplen; static int16_t *soft;
static uint32_t turn(const tx_t *b, int f) { return (uint32_t)(int64_t)(llround((b->mhz - f) * (double)b->n / FS) * 4294967296.0 / b->n); }
static void table(uint32_t *t, int lvl) { for (int p = 0; p < 4096; p++) for (int a = 0; a < 16; a++) t[p << 4 | a] = (uint32_t)(uint16_t)(C[p] * lvl / 256 * (a + 1) / 16) | (uint32_t)(uint16_t)(C[(p - 1024) & 4095] * lvl / 256 * (a + 1) / 16) << 16; }
static const tx_t *near(int f, int *lvl) { const tx_t *b = 0; int far = 10; for (int i = 0; i < nt; i++) if (abs(T[i].mhz - f) < far) { far = abs(T[i].mhz - f); b = &T[i]; } *lvl = far <= 6 ? 256 : 256 * (10 - far) / 4; return b; }      /* the filter lets about 20 MHz through; its shape is a guess */
static void *work_out(void *x) {
    (void)x; static uint32_t t[65536];
    for (;; usleep(20000)) { if (STATE != 1) continue; const int f = cached; int lvl; const tx_t *b = near(f, &lvl); if (!b) { STATE = 0; continue; }
        if (room < b->n) { free(LOOP); LOOP = malloc((size_t)b->n * 4); room = LOOP ? b->n : 0; if (!LOOP) { say("not enough memory to work ahead"); return 0; } }
        table(t, lvl); const uint32_t rot = turn(b, f); uint32_t r = 0, i = 0; for (; i < b->n && ((i & 65535) || tuned == f); i++, r += rot) LOOP[i] = t[(uint16_t)(b->ph[i] + (r >> 16 & 0xfff0))];
        looplen = b->n; __sync_synchronize(); STATE = i < b->n ? 0 : 2; }
}
static void hear(uint32_t *pos, uint32_t *o) {
    static const tx_t *tb; static int tl = -1, was, still; const int f = tuned; int lvl; const tx_t *b = near(f, &lvl);
    const uint32_t from = rnd() % (NN - SLOT), *z = (const uint32_t *)(const void *)noise + from; if (!b) { memcpy(o, z, SLOT * 4); return; }
    if (f != was) { was = f; still = 0; } else still++;
    if (STATE == 2 && cached != f) STATE = 0; else if (!STATE && still > 150) { cached = f; __sync_synchronize(); STATE = 1; }
    if (STATE == 2) { __sync_synchronize(); uint32_t p = *pos % looplen; int16_t *restrict q = (int16_t *)(void *)o; const int16_t *restrict y = soft + 2 * from;
        for (uint32_t left = SLOT * 2; left;) { const uint32_t m = (looplen - p) * 2 < left ? (looplen - p) * 2 : left; const int16_t *restrict s = (const int16_t *)(const void *)(LOOP + p); for (uint32_t i = 0; i < m; i++) q[i] = (int16_t)(s[i] + y[i]); q += m; y += m; left -= m; p += m / 2; if (p == looplen) p = 0; }
        *pos = p; return; }
    if (tl != lvl || tb != b) { tl = lvl; tb = b; table(TAB, lvl); }
    const uint32_t rot = turn(b, f), n = b->n; uint32_t p = *pos % n;
    for (uint32_t left = SLOT; left;) { const uint32_t m = n - p < left ? n - p : left; const uint16_t *s = b->ph + p; uint32_t r = p * rot;
        for (uint32_t i = 0; i < m; i++, r += rot) o[i] = TAB[(uint16_t)(s[i] + (r >> 16 & 0xfff0))] + (z[i] >> 3 & 0x001f001f);
        o += m; z += m; left -= m; p += m; if (p == n) p = 0; }
    *pos = p;
}
static void *listen_(void *x) {
    (void)x; struct sched_param sp = { .sched_priority = 60 }; sched_setscheduler(0, SCHED_FIFO, &sp); static uint32_t w[SLOT]; uint32_t pos = 0, end = 0; int slot = 0, prev = -1, was = 0; struct timespec t = { 0 };
    for (;;) {
        if (!on) { was = 0; prev = -1; usleep(3000); continue; } if (!was) { clock_gettime(CLOCK_MONOTONIC, &t); was = 1; }
        hear(&pos, w); t.tv_nsec += 1000000; if (t.tv_nsec >= 1000000000) { t.tv_nsec -= 1000000000; t.tv_sec++; }
        struct timespec n; clock_gettime(CLOCK_MONOTONIC, &n); int64_t behind = (int64_t)(n.tv_sec - t.tv_sec) * 1000000000 + n.tv_nsec - t.tv_nsec; if (behind > 0) { if (behind > 1000000) t = n; } else clock_nanosleep(CLOCK_MONOTONIC, TIMER_ABSTIME, &t, 0);
        /* the last word of a part is written when the next part begins; the first word tells a program that a part was begun, so it always changes */
        for (int a = 0; a < 2; a++) { uint8_t *r = ring + 0x780 + a * 0x5A000; if (prev >= 0) *(volatile uint32_t *)(void *)(r + (prev + 1) * SLOT * 4 - 4) = end; }
        uint32_t e = w[SLOT - 1];
        for (int a = 0; a < 2; a++) { uint8_t *q = ring + 0x780 + a * 0x5A000 + slot * SLOT * 4; volatile uint32_t *r = (volatile uint32_t *)(void *)q; const uint32_t o0 = r[0], om = r[0x1800], oe = r[SLOT - 1];
            r[0] = w[0] == o0 ? o0 ^ 1 : w[0]; memcpy(q + 4, w + 1, 0x5ffc); r[0x1800] = w[0x1800] == om ? om ^ 1 : w[0x1800]; memcpy(q + 0x6004, w + 0x1801, SLOT * 4 - 0x6008); if (!a && e == oe) e ^= 1; }
        end = e; prev = slot; slot = (slot + 1) % 3; if (!(slot)) dtcm[0xAAD0 / 4] = 1;       /* the radio's own gain control works until a program writes 0 here, again and again */
    }
    return 0;
}
int main(void) {
    for (int i = 0; i < 4097; i++) C[i] = (int16_t)lrint(2000 * cos(i * 2 * M_PI / 4096)); noise = malloc((size_t)NN * 4); for (int i = 0; i < 2 * NN; i++) { uint32_t r = rnd(); noise[i] = (int16_t)((int)(r & 255) + (int)(r >> 8 & 255) + (int)(r >> 16 & 255) + (int)(r >> 24) - 510); }
    soft = malloc((size_t)NN * 4); for (int i = 0; i < 2 * NN; i++) soft[i] = noise[i] >> 3 & 31;
    int m = open("/dev/mem", O_RDWR | O_SYNC); ring = mmap64(0, 0xB5000, PROT_READ | PROT_WRITE, MAP_SHARED, m, 0xFAD76000LL); void *d = mmap64(0, 0x10000, PROT_READ | PROT_WRITE, MAP_SHARED, m, 0xF8000000LL); if (ring == MAP_FAILED || d == MAP_FAILED) { say("no memory at its place: %s", strerror(errno)); return 1; }
    dtcm = d; memset(ring, 0, 0xB5000); dtcm[0x4268 / 4] = 40; dtcm[0xAAD0 / 4] = 1; mkfifo("/dev/g3/radio", 0600); int f = open("/dev/g3/radio", O_RDWR); pthread_t t; pthread_create(&t, 0, listen_, 0); pthread_create(&t, 0, load, 0); pthread_create(&t, 0, work_out, 0);
    char b[512]; ssize_t n; while ((n = read(f, b, sizeof b - 1)) > 0) { b[n] = 0; for (char *s, *l = strtok_r(b, "\n", &s); l; l = strtok_r(0, "\n", &s)) {
        unsigned c = 0; char p[300] = ""; sscanf(l, "%x %299s", &c, p); uint8_t v[150]; int k = 0; for (unsigned y; k < 150 && sscanf(p + 2 * k, "%2x", &y) == 1; k++) v[k] = (uint8_t)y;
        if (c != 0x41) { say("command 0x%x is not imitated (only 0x41, listen)", c); continue; }
        int fr = -1, w = -1; for (int i = 0; i < k;) { if (v[i] == 1 && i + 2 < k) { fr = v[i + 1] | v[i + 2] << 8; i += 3; } else if (v[i] == 4 && i + 2 < k) i += 3; else if (v[i] == 10 && i + 2 < k) { w = v[i + 1]; i += 3; } else { say("a command it can't read: %s", p); break; } }
        if (fr >= 0) tuned = fr + 3186; if (w >= 0) on = w; if (w > 0) say("listens on %d MHz", tuned); else if (!w) say("back to normal"); } }
    return 0;
}
