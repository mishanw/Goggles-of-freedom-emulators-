/* Stands in for the chips of the HDZero goggles. Loaded into the goggles' own, unchanged program with LD_PRELOAD: it answers what the program asks
 * the screen driver (/dev/fb0) and the chips on the three I2C buses. Everything else is a real device of the pretend computer, or a file. SPDX: MIT */
#define _GNU_SOURCE
#include "hw.h"
#include <dlfcn.h>
#include <errno.h>
#include <fcntl.h>
#include <linux/fb.h>
#include <linux/i2c-dev.h>
#include <linux/i2c.h>
#include <linux/rtc.h>
#include <stdarg.h>
#include <stdlib.h>
#include <string.h>
#include <sys/mman.h>
#include <sys/syscall.h>
#include <time.h>
#include <unistd.h>
#define MAXFD 1024
enum { NONE, FB, I2C1, I2C2, I2C3, EV, RTC };
static unsigned char kind[MAXFD]; static hw_t *hw;
static hw_t *H(void) {
    if (!hw) { int f = syscall(SYS_open, HW_PATH, O_RDWR | O_CLOEXEC); void *p = f < 0 ? MAP_FAILED : mmap(0, sizeof(hw_t), PROT_READ | PROT_WRITE, MAP_SHARED, f, 0); if (f >= 0) syscall(SYS_close, f); if (p == MAP_FAILED) { static hw_t none; return &none; } hw = p; }
    return hw;
}
int open(const char *p, int fl, ...) {
    mode_t m = 0; if (fl & (O_CREAT | O_TMPFILE)) { va_list a; va_start(a, fl); m = va_arg(a, mode_t); va_end(a); }
    int k = NONE; if (!strcmp(p, "/dev/fb0")) { k = FB; p = FB_PATH; fl = O_RDWR; } else if (!strncmp(p, "/dev/i2c-", 9) && p[9] >= '1' && p[9] <= '3' && !p[10]) k = I2C1 + p[9] - '1'; else if (!strncmp(p, "/dev/input/event", 16)) k = EV; else if (!strcmp(p, "/dev/rtc") || !strcmp(p, "/dev/rtc0")) k = RTC;
    if ((k >= I2C1 && k <= I2C3) || k == RTC) { p = "/dev/null"; fl = O_RDWR; }
    int f = syscall(SYS_open, p, fl | O_LARGEFILE, m); if (f < 0) return -1;
    if (f < MAXFD) kind[f] = k; return f;
}
int open64(const char *, int, ...) __attribute__((alias("open")));
int close(int f) { static int (*real)(int); if (!real) real = dlsym(RTLD_NEXT, "close"); if (f >= 0 && f < MAXFD) kind[f] = NONE; return real(f); }
/* The kernel's input events have 32-bit times (16 bytes); a program built with a newer C library has 64-bit ones (24 bytes) */
ssize_t read(int f, void *b, size_t n) {
    static ssize_t (*real)(int, void *, size_t); if (!real) real = dlsym(RTLD_NEXT, "read");
    if (f < 0 || f >= MAXFD || kind[f] != EV || n != 24) return real(f, b, n);
    uint32_t e[4]; ssize_t r = real(f, e, 16); if (r != 16) return r; int64_t t[2] = { e[0], e[1] }; memcpy(b, t, 16); memcpy((char *)b + 16, e + 2, 8); return 24;
}

/* ---- the chips ---- */
static uint8_t rd(hw_t *h, int bus, int a, int r) {
    if (bus == 1 && a == 0x64) {                                    /* the FPGA of the goggles */
        if (r >= 0x98 && r <= 0x9f) {                               /* a radio chip's register, asked for through 0x90 to 0x92 */
            uint32_t ad = h->i2c[1][a][0x91] | (h->i2c[1][a][0x92] & 15) << 8, v = h->spi[h->i2c[1][a][0x92] >> 4 & 7][ad]; return v >> 8 * (r & 3); }
        if (r == 0x11) return h->signal ? 1 : 0xff;                 /* the picture's timing is locked */
        if (r == 0x18 || r == 0x19) return 0xe5; if (r == 0x1b) return 1; if (r == 0xff) return 0x12;
    }
    if (bus == 1 && a == 0x65 && r == 0) return 1;                  /* the screens are up */
    if (bus == 1 && (a == 0x44 || a == 0x45)) { if (r == 1) return h->signal ? 0x68 : 0x80; if (r == 0x0b) return 0xd0; if (r == 0) return 0x11; }      /* analog video: locked, NTSC */
    if (bus == 0 && a == 0x4c && r == 0) return 0x54;               /* HDMI out */
    if (bus == 2 && (a == 0x49 || a == 0x48)) {                                 /* HDMI in: 1920 x 1080, 60 pictures a second */
        if (r == 0) return 0x54; if (r == 0x99) return h->signal ? 8 : 0; if (r == 0x18) return 16; if (r == 0x9a) return 46;
        static const uint8_t t[] = { 0x98, 0x08, 0x80, 0x07 }; if (r >= 0x9c && r <= 0x9f) return t[r - 0x9c]; if (r == 0xa3) return 0x65; if (r == 0xa4) return 0x44; if (r == 0xa5) return 0x38; }
    if (bus == 0 && a == 0x68) {                                    /* the motion sensor: flat on the table, and a little shake so that the goggles don't fall asleep */
        if (r == 0) return 0x24; if (r == 0x21) return 1; if (r == 3) return 0xd0; if (r == 0x1d) return 0x80;
        static unsigned s = 1; if (r >= 0x0c && r < 0x18) { int v = r < 0x12 ? (r - 0xc) / 2 == 2 ? 8192 : 0 : (int)((s = s * 1103515245 + 12345) >> 16 & 63) - 32 + (h->moving ? 900 : 0); return v >> 8 * (r & 1); } }
    return h->i2c[bus][a][r];
}
static void wr(hw_t *h, int bus, int a, int r, uint8_t v) {
    h->i2c[bus][a][r] = v;
    if (bus == 1 && a == 0x64 && r == 0x90 && v != 0x10) { uint8_t *q = (uint8_t *)h->i2c[1][a]; uint32_t ad = q[0x91] | (q[0x92] & 15) << 8; h->spi[q[0x92] >> 4 & 7][ad] = q[0x93] | q[0x94] << 8 | q[0x95] << 16 | (uint32_t)q[0x96] << 24; }
}
static int i2c(int bus, struct i2c_rdwr_ioctl_data *d) {
    hw_t *h = H(); int reg = 0;
    static const uint8_t there[3][8] = { { 0x4c, 0x4d, 0x68, 0x48 }, { 0x64, 0x65, 0x44, 0x45 }, { 0x49, 0x48 } }; if (d->nmsgs && !memchr(there[bus], d->msgs[0].addr, 8)) { errno = ENXIO; return -1; }
    for (unsigned i = 0; i < d->nmsgs; i++) {
        struct i2c_msg *m = &d->msgs[i]; const int a = m->addr & 127, fixed = bus == 0 && a == 0x68;
        if (m->flags & I2C_M_RD) { for (int k = 0; k < m->len; k++) m->buf[k] = rd(h, bus, a, (reg + k) & 255); }
        else if (m->len) { reg = m->buf[0]; for (int k = 1; k < m->len; k++) wr(h, bus, a, fixed && reg == 0x5e ? reg : (reg + k - 1) & 255, m->buf[k]); }
    }
    return (int)d->nmsgs;
}
static int fb(int req, void *p) {
    hw_t *h = H(); const uint32_t w = h->w ? h->w : 1920, hh = h->h ? h->h : 1080;
    if (req == FBIOGET_VSCREENINFO) { struct fb_var_screeninfo *v = p; memset(v, 0, sizeof *v); v->xres = v->xres_virtual = w; v->yres = hh; v->yres_virtual = hh * 2; v->bits_per_pixel = 32; v->red.offset = 16; v->green.offset = 8; v->transp.offset = 24; v->red.length = v->green.length = v->blue.length = v->transp.length = 8; return 0; }
    if (req == FBIOGET_FSCREENINFO) { struct fb_fix_screeninfo *x = p; memset(x, 0, sizeof *x); strcpy(x->id, "disp"); x->smem_len = 1920 * 1200 * 4; x->line_length = w * 4; return 0; }
    if (req == FBIOPAN_DISPLAY) { uint32_t n = __sync_add_and_fetch(&h->pushes, 1); for (int i = 0; i < 25 && (int32_t)(h->shown - n) < 0; i++) usleep(2000); return 0; }      /* the next picture when this one was drawn */
    return 0;
}
/* The scan asks both receivers "do you see a picture" (aa 55 01 11) and looks at the answer a few milliseconds later. The pretend receivers need longer than real ones, so the question waits for them */
ssize_t write(int f, const void *b, size_t n) {
    static ssize_t (*real)(int, const void *, size_t); if (!real) real = dlsym(RTLD_NEXT, "write");
    static __thread uint32_t last; const ssize_t r = real(f, b, n); const int e = errno;
    if (n <= 4) for (size_t i = 0; i < n; i++) last = last << 8 | ((const unsigned char *)b)[i];
    if (n <= 4 && last == 0xaa550111) { last = 0; usleep(50000); }
    errno = e; return r;
}
int ioctl(int f, int req, ...) {
    static int (*real)(int, int, ...); if (!real) real = dlsym(RTLD_NEXT, "ioctl"); va_list a; va_start(a, req); void *p = va_arg(a, void *); va_end(a);
    const int k = f >= 0 && f < MAXFD ? kind[f] : NONE;
    if (k == FB) return fb(req, p); if (k >= I2C1 && k <= I2C3) return req == I2C_RDWR ? i2c(k - I2C1, p) : 0;
    if (k == RTC) { if (req != (int)RTC_RD_TIME) return 0; time_t t = time(0); struct tm m; gmtime_r(&t, &m); struct rtc_time *r = p; r->tm_sec = m.tm_sec; r->tm_min = m.tm_min; r->tm_hour = m.tm_hour; r->tm_mday = m.tm_mday; r->tm_mon = m.tm_mon; r->tm_year = m.tm_year; r->tm_wday = m.tm_wday; r->tm_yday = m.tm_yday; r->tm_isdst = 0; return 0; }      /* its clock is the pretend computer's */
    return real(f, req, p);
}
