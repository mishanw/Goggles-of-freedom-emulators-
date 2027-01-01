/* The pretend radio of the Goggles 2 emulator: a USB device made of nothing but this program. The kernel's own "USB over a socket" driver (vhci-hcd) takes it for a real one, so
 * programs that talk to /dev/bus/usb directly find it. No DJI software, no radio: it follows Naco's written description of what the radio answers, accepts any bytes as firmware and
 * plays a made-up picture signal, or a recording.
 * One program with several names: g2radio (the radio itself), radio (asks it things), fastboot (a small stand-in, in the goggles), and inside the radio's own closed-off shell
 * busybox, pigeon_tune, pigeon_iq_direct, pigeon_raw4, stop, start, mount.   SPDX: MIT */
#define _GNU_SOURCE
#include <arpa/inet.h>
#include <dirent.h>
#include <errno.h>
#include <fcntl.h>
#include <linux/usbdevice_fs.h>
#include <math.h>
#include <poll.h>
#include <sched.h>
#include <signal.h>
#include <stdarg.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/ioctl.h>
#include <sys/mman.h>
#include <sys/mount.h>
#include <sys/prctl.h>
#include <sys/socket.h>
#include <sys/stat.h>
#include <sys/syscall.h>
#include <sys/system_properties.h>
#include <sys/un.h>
#include <sys/wait.h>
#include <time.h>
#include <unistd.h>
#include "gfx.h"
#define REC 11520
#define MAGIC 0x32474D46u
static double now(void) { struct timespec t; clock_gettime(CLOCK_MONOTONIC, &t); return (double)t.tv_sec + (double)t.tv_nsec / 1e9; }
static int all(int fd, void *p, size_t n, int wr) { uint8_t *b = p; while (n) { ssize_t k = wr ? send(fd, b, n, MSG_NOSIGNAL) : read(fd, b, n); if (k < 0 && errno == EINTR) continue; if (k <= 0) return -1; b += k; n -= (size_t)k; } return 0; }
static void say(const char *f, ...) {
    char b[600]; va_list a; va_start(a, f); int n = snprintf(b, sizeof b, "<5>g3: radio: "); n += vsnprintf(b + n, sizeof b - (size_t)n - 1, f, a); va_end(a); if (n > (int)sizeof b - 2) n = sizeof b - 2; b[n++] = '\n';
    static int k = -1; if (k < 0) k = open("/dev/kmsg", O_WRONLY | O_CLOEXEC); if (k >= 0) (void)!write(k, b, (size_t)n);
}

/* ---- asking the radio, from the programs with other names ---- */
static socklen_t where(struct sockaddr_un *a) { memset(a, 0, sizeof *a); a->sun_family = AF_UNIX; memcpy(a->sun_path + 1, "g2radio", 7); return (socklen_t)(offsetof(struct sockaddr_un, sun_path) + 8); }
static int ask(const char *q, char *r, size_t n) {              /* r NULL: leaves the line open and gives it back */
    struct sockaddr_un a; socklen_t l = where(&a); int s = socket(AF_UNIX, SOCK_STREAM | SOCK_CLOEXEC, 0); if (connect(s, (struct sockaddr *)&a, l) || all(s, (void *)(uintptr_t)q, strlen(q), 1) || all(s, "\n", 1, 1)) { close(s); return -1; }
    if (!r) return s;
    size_t k = 0; ssize_t g; while (k < n - 1 && (g = read(s, r + k, n - 1 - k)) > 0) k += (size_t)g; r[k] = 0; close(s); return 0;
}

/* ---- the radio's small programs ---- */
static int tune_main(int c, char **v) {
    char r[200], q[80]; const char *w = c > 1 ? v[1] : ""; int set = !strcmp(w, "tune") || !strcmp(w, "set"), go = !strcmp(w, "tune") || !strcmp(w, "go"); int x = c > 2 ? atoi(v[2]) : 0, y = c > 3 ? atoi(v[3]) : x;
    if (!(!strcmp(w, "show") && c == 2) && !(!strcmp(w, "go") && c == 2) && !(set && c > 2 && c < 5 && x >= 2284 && x <= 2739 && y >= 2284 && y <= 2739)) { puts("usage: pigeon_tune show | set NF [NF2] | go | tune NF [NF2]  (2284..2739)"); return 1; }
    if (strcmp(w, "go")) {
        if (ask("pair", r, sizeof r)) return 2; if (!strcmp(r, "none")) { puts("no hook"); return 4; }
        if (!strcmp(r, "junk")) { sleep(1); puts("no answer from the hook"); return set ? 5 : 0; } puts(r); if (!set) return 0;
        snprintf(q, sizeof q, "set %d %d", x, y); if (ask(q, r, sizeof r)) return 5; puts(r);
    }
    if (go) { if (ask("go", r, sizeof r)) return 2; puts(r); return strncmp(r, "search", 6) ? 6 : 0; }
    return 0;
}
static int iq_main(int c, char **v, int four) {                  /* four: pigeon_raw4, the samples of all four antennas as they are */
    int secs = c > 1 ? atoi(v[1]) : 0; if (secs < 1 || secs > 3600) { puts(four ? "usage: pigeon_raw4 SECONDS(1..3600)" : "usage: pigeon_iq_direct SECONDS(1..3600) [mode]"); return 1; }
    if (four) close(open("/tmp/pigeon_direct", O_WRONLY | O_CREAT, 0644)); else if (!access("/tmp/pigeon_direct", F_OK)) { puts("pigeon_raw4 ran since the radio was loaded: an ordinary write would send the wrong memory. Load the radio again"); return 6; }
    int s = ask(four ? "send4" : "send", NULL, 0); if (s < 0) { puts("open bulk10 failed"); return 4; }
    double end = now() + secs; struct pollfd f = { s, POLLIN, 0 };
    while (now() < end && access("/tmp/pigeon_stop", F_OK)) if (poll(&f, 1, 100) > 0) { puts("usb write failed"); return 5; }
    puts(four ? "[raw4] done" : "[iq_direct] done"); return 0;
}
static int devmem(int c, char **v) {
    char q[120], r[60]; if (c < 2) return 1; unsigned long a = strtoul(v[1], 0, 0);
    if (c > 3) { snprintf(q, sizeof q, "poke %lx %lx", a, strtoul(v[3], 0, 0)); return ask(q, r, sizeof r) || strcmp(r, "ok"); }
    snprintf(q, sizeof q, "peek %lx", a); if (ask(q, r, sizeof r)) return 1; puts(r); return 0;
}
static const char *base(const char *p) { const char *b = strrchr(p, '/'); return b ? b + 1 : p; }
static int killall(int c, char **v) {
    int sig = SIGTERM, hit = 0, i = 1; if (c > 1 && v[1][0] == '-') { sig = atoi(v[1] + 1); if (!sig) sig = SIGKILL; i++; }
    for (; i < c; i++) { DIR *d = opendir("/proc"); struct dirent *e; int k = 0; while (d && (e = readdir(d))) { int p = atoi(e->d_name); if (p < 2 || p == getpid()) continue; char f[40], b[256]; snprintf(f, sizeof f, "/proc/%d/cmdline", p); int h = open(f, O_RDONLY | O_CLOEXEC); if (h < 0) continue; ssize_t n = read(h, b, sizeof b - 1); close(h); if (n <= 0) continue; b[n] = 0; if (!strcmp(base(b), v[i]) && !kill(p, sig)) k++; } if (d) closedir(d); if (!k) fprintf(stderr, "killall: %s: no process killed\n", v[i]); hit += k; }
    return !hit;
}
static int busybox(int c, char **v) {
    if (c < 2) return 1; if (!strcmp(v[1], "devmem")) return devmem(c - 1, v + 1); if (!strcmp(v[1], "killall")) return killall(c - 1, v + 1);
    char p[80]; snprintf(p, sizeof p, "/sbin/%s", v[1]); if (access(p, X_OK)) snprintf(p, sizeof p, "/system/bin/%s", v[1]); if (access(p, X_OK)) { fprintf(stderr, "%s: applet not found\n", v[1]); return 127; }
    execv(p, v + 1); return 127;
}
static int mount_main(int c, char **v) {                        /* the control files of the radio's Linux, of which only one number is looked at */
    int cg = 0; for (int i = 1; i < c; i++) if (!strcmp(v[i], "cgroup")) cg = 1;
    if (!cg) { execv("/system/bin/mount", v); return 127; }
    const char *at = v[c - 1]; if (mount("tmpfs", at, "tmpfs", 0, "mode=755")) { perror("mount"); return 1; } char p[200]; snprintf(p, sizeof p, "%s/cpu.rt_runtime_us", at); int f = open(p, O_WRONLY | O_CREAT, 0644); (void)!write(f, "950000\n", 7); return 0;
}
static int service_main(const char *me, int c, char **v) { char q[100], r[40]; if (c < 2) return 1; snprintf(q, sizeof q, "svc %s %.60s", me, v[1]); return ask(q, r, sizeof r); }

/* ---- fastboot, the few words of it that are needed ---- */
static int num(const char *d, const char *f, int b) { char p[300], t[32] = ""; snprintf(p, sizeof p, "/sys/bus/usb/devices/%s/%s", d, f); int h = open(p, O_RDONLY); if (h < 0) return -1; (void)!read(h, t, sizeof t - 1); close(h); return (int)strtol(t, 0, b); }
static int fb_find(void) {
    DIR *d = opendir("/sys/bus/usb/devices"); struct dirent *e; int fd = -1;
    while (d && fd < 0 && (e = readdir(d))) { if (!strchr(e->d_name, ':') || num(e->d_name, "bInterfaceClass", 16) != 0xff || num(e->d_name, "bInterfaceSubClass", 16) != 0x42 || num(e->d_name, "bInterfaceProtocol", 16) != 3) continue;
        char p[80], u[64]; snprintf(u, sizeof u, "%.*s", (int)(strchr(e->d_name, ':') - e->d_name), e->d_name); snprintf(p, sizeof p, "/dev/bus/usb/%03d/%03d", num(u, "busnum", 10), num(u, "devnum", 10)); unsigned i = 0; fd = open(p, O_RDWR | O_CLOEXEC); if (fd >= 0 && ioctl(fd, USBDEVFS_CLAIMINTERFACE, &i)) { close(fd); fd = -1; } }
    if (d) closedir(d); return fd;
}
static int bulk(int fd, unsigned ep, void *p, unsigned n) { struct usbdevfs_bulktransfer b = { ep, n, 30000, p }; return ioctl(fd, USBDEVFS_BULK, &b); }
static int fb_say(int fd, const char *q, char *r) { if (bulk(fd, 1, (void *)(uintptr_t)q, (unsigned)strlen(q)) < 0) return -1; for (;;) { int n = bulk(fd, 0x81, r, 64); if (n < 4) return -1; r[n] = 0; if (!strncmp(r, "INFO", 4)) { fprintf(stderr, "(bootloader) %s\n", r + 4); continue; } return strncmp(r, "FAIL", 4) ? 0 : 1; } }
static int fastboot(int c, char **v) {
    char r[65], q[128]; int i = 1; if (c > 2 && !strcmp(v[1], "-s")) i = 3; const char *w = i < c ? v[i] : "";
    if (!strcmp(w, "devices")) { int fd = fb_find(); if (fd >= 0) puts("emulator\tfastboot"); return 0; }
    int flash = !strcmp(w, "flash") && c == i + 3, var = !strcmp(w, "getvar") && c == i + 2; if (!flash && !var) { fprintf(stderr, "emulator: fastboot knows only devices, getvar NAME, flash PARTITION FILE\n"); return 1; }
    uint8_t *b = NULL; struct stat st = { 0 }; if (flash) { int f = open(v[i + 2], O_RDONLY | O_CLOEXEC); if (f < 0 || fstat(f, &st) || !st.st_size) { fprintf(stderr, "error: cannot load '%s'\n", v[i + 2]); return 1; } b = mmap(0, (size_t)st.st_size, PROT_READ, MAP_PRIVATE, f, 0); if (b == MAP_FAILED) return 1; }
    int fd = fb_find(); if (fd < 0) fprintf(stderr, "< waiting for any device >\n"); while (fd < 0) { usleep(200000); fd = fb_find(); }
    double t0 = now(), t = t0; int e;
    if (var) { snprintf(q, sizeof q, "getvar:%.60s", v[i + 1]); e = fb_say(fd, q, r); fprintf(stderr, "%s: %s\nFinished. Total time: %.3fs\n", v[i + 1], e < 0 ? "?" : r + 4, now() - t0); return e != 0; }
    fprintf(stderr, "Sending '%s' (%lld KB) ", v[i + 1], (long long)(st.st_size + 1023) / 1024); snprintf(q, sizeof q, "download:%08x", (unsigned)st.st_size); e = fb_say(fd, q, r);
    if (!e && strncmp(r, "DATA", 4)) e = 1;
    for (off_t o = 0; !e && o < st.st_size;) { unsigned n = st.st_size - o > 262144 ? 262144 : (unsigned)(st.st_size - o); int k = bulk(fd, 1, b + o, n); if (k <= 0) e = -1; else o += k; }
    if (!e) { int n = bulk(fd, 0x81, r, 64); if (n < 4) e = -1; else { r[n] = 0; e = strncmp(r, "OKAY", 4) != 0; } }
    if (!e) { fprintf(stderr, "OKAY [%7.3fs]\nWriting '%s' ", now() - t, v[i + 1]); t = now(); snprintf(q, sizeof q, "flash:%.60s", v[i + 1]); e = fb_say(fd, q, r); }
    if (e) { fprintf(stderr, "FAILED (%s)\nfastboot: error: Command failed\n", e < 0 ? "Status read failed" : r + 4); return 1; }
    fprintf(stderr, "OKAY [%7.3fs]\nFinished. Total time: %.3fs\n", now() - t, now() - t0); return 0;
}

/* ---- the signal ---- */
#define FRAME 256256                                            /* samples of one NTSC frame at 7.68 MS/s, exactly; the colour carrier fits into two frames */
static int8_t *made; static const uint8_t *rec; static size_t rec_n, *rec_at; static unsigned rec_k; static char rec_name[200] = "made-up"; static int mhz = 5917, tuned = 5470 + 2656 - 2283;
static inline int8_t code(float ire) { return (int8_t)lrintf((-2.f + (ire + 40.f) / 140.f * 3.6f) / 3.84f * 128.f); }       /* sync tip 2 MHz below the centre, white 1.6 MHz above */
static void make_signal(void) {
    enum { W = 720, H = 484 }; cv_t c = { calloc(W * H, 4), W, H }; static const uint32_t bar[] = { 0xffcecece, 0xffc3c376, 0xff64b2b2, 0xff59a759, 0xff964996, 0xff8c3e3e, 0xff2d2d7a };     /* mild colours: full ones swing below blank, where receivers look for the sync tip's gap */
    for (int i = 0; i < 7; i++) g_box(&c, i * 103, 0, 103, 300, 0, bar[i]); for (int x = 0; x < W; x++) g_box(&c, x, 300, 1, 60, 0, 0xff000000u | (uint32_t)(x * 255 / W) * 0x10101u); g_box(&c, 0, 360, W, H - 360, 0, 0xff303030);
    g_box(&c, 130, 120, 460, 100, 0, 0xff000000); g_mid(&c, &F32, W / 2, 128, "PRETEND RADIO", 0xffffffff); g_mid(&c, &F25, W / 2, 176, "Goggles 2 emulator", 0xffffffff);
    int8_t *m = malloc(2 * FRAME); const double line = 1e6 / 15734.265734, hl = line / 2; const double w = 2 * M_PI * 3.579545454545;
    for (int n = 0; n < 2 * FRAME; n++) {
        double t = n / 7.68; int h = (int)(t / hl); float x = (float)(t - h * hl); int j = h % 1050, f = j % 525, odd = j >= 525; float lx = j & 1 ? x + (float)hl : x; float ire = 0;     /* the lines run through both fields: the second one starts in the middle of a line */
        if (f < 18) { if (f >= 6 && f < 12 ? x < 27.1f : x < 2.3f) ire = -40; }
        else { float s = sinf((float)fmod(w * t, 2 * M_PI)); if (lx < 4.7f) ire = -40; else if (lx > 5.3f && lx < 7.8f) ire = -20 * s;
            else if (f >= 42 && lx > 9.8f && lx < 62.3f) { int r = ((f - (j & 1) - 42) / 2) * 2 + odd, q = (int)((lx - 9.8f) / 52.5f * W); if (r >= 0 && r < H) { uint32_t p = c.p[r * W + q]; float R = (float)(p >> 16 & 255) / 255, G = (float)(p >> 8 & 255) / 255, B = (float)(p & 255) / 255, Y = .299f * R + .587f * G + .114f * B;
                ire = 7.5f + 92.5f * (Y + .492f * (B - Y) * s + .877f * (R - Y) * cosf((float)fmod(w * t, 2 * M_PI))); } } }
        m[n] = code(ire);
    }
    free(c.p); made = m;
}
#define MAGIC4 0x34574152u                                      /* "RAW4" */
static int rec4;
static int load(const char *f, char *why, size_t wn) {          /* Naco's records, one after another: 16 bytes of header, then the bytes it announces */
    int h = open(f, O_RDONLY | O_CLOEXEC); struct stat s; if (h < 0 || fstat(h, &s)) { snprintf(why, wn, "%s: %s", f, strerror(errno)); if (h >= 0) close(h); return -1; }
    const uint8_t *p = s.st_size ? mmap(0, (size_t)s.st_size, PROT_READ, MAP_PRIVATE, h, 0) : MAP_FAILED; close(h); if (p == MAP_FAILED) { snprintf(why, wn, "%s: empty", f); return -1; }
    size_t *at = NULL, k = 0, o = 0; uint32_t q[4], first = 0; while (o + 16 <= (size_t)s.st_size) { memcpy(q, p + o, 16); if (!first) first = q[0]; if (q[0] == MAGIC4) q[2] = q[1]; if (q[0] != first || (q[0] != MAGIC && q[0] != MAGIC4) || !q[2] || q[2] > (size_t)s.st_size - o - 16) break; if (!(k & 1023)) at = realloc(at, (k + 1025) * sizeof *at); at[k++] = o; o += 16 + q[2]; }
    if (!k) { munmap((void *)(uintptr_t)p, (size_t)s.st_size); snprintf(why, wn, "%s: not a recording in Naco's format (it starts with FMG2 or RAW4)", f); return -1; }
    if (rec) { munmap((void *)(uintptr_t)rec, rec_n); free(rec_at); } at[k] = o; rec = p; rec_n = (size_t)s.st_size; rec_at = at; rec_k = (unsigned)k; rec4 = first == MAGIC4; snprintf(rec_name, sizeof rec_name, "%s", f); return 0;
}
static uint32_t rnd(void) { static uint32_t x = 2463534242u; x ^= x << 13; x ^= x >> 17; x ^= x << 5; return x; }
static int send_new4; static uint8_t *out; static size_t out_n, out_at, out_cap; static uint32_t seq; static uint64_t made_at; static unsigned rec_i; static uint32_t rec_base;
static int next_record(void) {                                  /* how many 1.5 ms steps it stands for */
    int steps = 1; const uint8_t *src = NULL; size_t n = REC; uint32_t h[4] = { MAGIC, 0, REC, 0 };
    if (rec && !rec4) { if (rec_i >= rec_k) rec_i = 0; src = rec + rec_at[rec_i]; memcpy(h, src, 16); src += 16; n = h[2]; if (!rec_i) rec_base = seq - h[1]; uint32_t s = h[1] + rec_base; if (rec_i && s - seq < 1000) steps += (int)(s - seq); seq = rec_i ? s : seq; rec_i++; }
    h[1] = seq++; if (16 + n > out_cap) out = realloc(out, out_cap = 16 + n); memcpy(out, h, 16); int8_t *d = (int8_t *)out + 16; int off = tuned - mhz;
    if (off > 6 || off < -6 || (!src && (!made || rec4))) { for (size_t i = 0; i < n; i += 4) { uint32_t r = rnd(); memcpy(d + i, &r, n - i < 4 ? n - i : 4); } }
    else {
        const int8_t sh = (int8_t)lrint(off * 33.333);
        if (src) for (size_t i = 0; i < n; i++) d[i] = (int8_t)(src[i] - (uint8_t)sh);
        else {
            const size_t p = (size_t)(made_at % (2 * FRAME)), a = 2 * FRAME - p < REC ? 2 * FRAME - p : REC; memcpy(d, made + p, a); memcpy(d + a, made, REC - a);
            const double per = 7.68e6 / 15734.265734; const int bx = (int)(made_at / FRAME * 4 % 340); static const int8_t white = 53;     /* a white box that wanders: the picture lives */
            for (long l = (long)((double)p / per); (double)l * per < (double)(p + REC); l++) { int f = (int)(l % 525 * 2 % 525), r = ((f - 42) / 2) * 2; if (r < 390 || r > 440) continue; long s = (long)((double)l * per) + 80 + bx - (long)p; for (long i = s < 0 ? 0 : s; i < s + 40 && i < REC; i++) d[i] = white; }
            uint32_t r = rnd(); for (int i = 0; i < REC; i++) { if (!(i & 7)) r = r * 1664525u + 1013904223u; d[i] = (int8_t)(d[i] + (int)(r >> (8 + 2 * (i & 7)) & 3) - 1 - sh); }
        }
    }
    made_at += REC; out_n = 16 + n; out_at = 0; return steps;
}
/* The four antennas (Naco's pigeon_raw4). One transfer for every 1.5 ms: the antennas 3, 4, 1, 2 one after another, each 23040 samples of 16-bit I and Q at 15.36 MS/s = 92160 bytes, then 1 to 1016 bytes of
 * which only the number says something: 1 + 8 * (count mod 127) + 1 if the four have just started. The radio's recorder runs 162 ms and stands still for 2: the 108th transfer lacks its last 864 samples (old ones
 * are in their place) and counts two, the next one is 3.5 ms later and has the "just started" mark.
 * The radio takes the slow part out of the samples: y = x - m, m += y / 16. A receiver puts it back, so it has to be missing here too (else waves follow every edge). Each antenna has a phase of its own. */
#define ANT 92160
static void slow_out(int16_t *x, int n, int m[2]) { for (int i = 0; i < 2 * n; i += 2) for (int q = 0; q < 2; q++) { const int y = x[i + q] * 256 - m[q]; m[q] += y >> 4; const int v = (y + 128) >> 8; x[i + q] = (int16_t)(v > 32767 ? 32767 : v < -32768 ? -32768 : v); } }
static float snr[4] = { 26, 22, 15, 18 }; static int four;       /* dB; below -50: no antenna */
static double next_four(void) {
    static int16_t *wave, *nz; static uint32_t ph, count; static int lap, last7, slow[2]; static int8_t was; double wait = .0015; const size_t room = 4 * ANT + 1024;
    if (!wave) { wave = malloc(8192 * 2); for (int i = 0; i < 4096; i++) { wave[2 * i] = (int16_t)lrint(16384 * cos(2 * M_PI * i / 4096)); wave[2 * i + 1] = (int16_t)lrint(16384 * sin(2 * M_PI * i / 4096)); }
        nz = malloc((1 << 19) * 2); for (int i = 0; i < 1 << 19; i++) { double a = (rnd() + 1.) / 4294967297., b = rnd() / 4294967296.; nz[i] = (int16_t)lrint(100 * sqrt(-2 * log(a)) * cos(2 * M_PI * b)); } int m[2] = { 0 }; slow_out(nz, 1 << 18, m); }
    if (send_new4) { send_new4 = 0; lap = 0; count = 0; slow[0] = slow[1] = 0; }
    const int off = tuned - mhz, on = off <= 6 && off >= -6 && (rec || made);
    if (rec4 && on) {                                           /* a recording: as it came from the radio, its pauses too */
        if (rec_i >= rec_k) rec_i = 0; const uint8_t *p = rec + rec_at[rec_i]; uint32_t n; memcpy(&n, p + 4, 4); if (n > room) n = room; if (room > out_cap) out = realloc(out, out_cap = room); memcpy(out, p + 16, n);
        const int s7 = (int)((n % ANT - 1) >> 3 & 127), d = rec_i ? (s7 - last7 + 127) % 127 : 1; last7 = s7; rec_i++; out_n = n; out_at = 0; return .0015 * (d > 0 && d < 24 ? d : 1);
    }
    int steps = next_record(); static int8_t d[REC]; memcpy(d, out + 16, out_n - 16 < REC ? out_n - 16 : REC); if (room > out_cap) out = realloc(out, out_cap = room);
    static int16_t iq[2 * 2 * REC]; for (int i = 0; i < REC; i++) { ph += (uint32_t)(was + d[i]) << 22; const int16_t *a = wave + 2 * (ph >> 20); ph += (uint32_t)(int)d[i] << 23; const int16_t *b = wave + 2 * (ph >> 20); was = d[i]; iq[4 * i] = a[0]; iq[4 * i + 1] = a[1]; iq[4 * i + 2] = b[0]; iq[4 * i + 3] = b[1]; }     /* a step of the made-up signal is 30 kHz */
    slow_out(iq, 2 * REC, slow);
    const int stop = lap == 107 && !rec, n = 2 * 2 * REC - (stop ? 2 * 864 : 0);
    for (int k = 0; k < 4; k++) { const float s = snr[(k + 2) & 3]; const int amp = !on || s < -50 ? 0 : (int)lrint(100 * M_SQRT2 * pow(10, (s > 40 ? 40 : s) / 20) * 2); int16_t *o = (int16_t *)(void *)(out + (size_t)k * ANT); const int16_t *z = nz + (rnd() % ((1 << 18) - 2 * REC)) * 2; const int c = (int)lrint(amp * cos(1.2 * k)) / 2, d1 = (int)lrint(amp * sin(1.2 * k)) / 2; for (int i = 0; i < n; i += 2) { o[i] = (int16_t)(((iq[i] * c - iq[i + 1] * d1) >> 14) + z[i]); o[i + 1] = (int16_t)(((iq[i] * d1 + iq[i + 1] * c) >> 14) + z[i + 1]); } }
    count += stop ? 2 : (uint32_t)steps; out_n = 4 * ANT + 1 + 8 * (count % 127) + (lap == 0); out_at = 0;
    if (stop) { made_at += 15360; ph = rnd(); slow[0] = slow[1] = 0; wait = .0035; lap = 0; } else { lap++; wait *= steps; } return wait;
}

/* ---- the USB device ---- */
enum { OFF, BOOT, FAST, RUN }; static const char *const MODE[] = { "off", "boot loader (2ca3:0040)", "fastboot (18d1:d00d)", "running (2ca3:5002)" };
static int mode, us = -1, port = 7; static double t_next, t_agent, t_gone; static int next_mode, next_own; static int own;     /* own: loaded over USB, not DJI's */
static double slowf = 1;
typedef struct { uint32_t s, n; } urb_t; static struct { urb_t q[256]; unsigned a, b; } in[16];
static uint32_t junk; static int pr[2], hdvt, hooked;
static int sender = -1, send_new; static double due; static uint64_t sent;
static uint8_t desc[600]; static int desc_n;
static void d_if(int n, int cls, int sub, int prt, int o, int i) { uint8_t x[9] = { 9, 4, (uint8_t)n, 0, (uint8_t)(!!o + !!i), (uint8_t)cls, (uint8_t)sub, (uint8_t)prt, 0 }; memcpy(desc + desc_n, x, 9); desc_n += 9; for (int k = 0; k < 2; k++) { int e = k ? i : o; if (!e) continue; uint8_t y[7] = { 7, 5, (uint8_t)e, 2, 0, 2, 0 }; memcpy(desc + desc_n, y, 7); desc_n += 7; } }
static void ids(int *v, int *p) { *v = mode == FAST ? 0x18d1 : 0x2ca3; *p = mode == FAST ? 0xd00d : mode == BOOT ? 0x40 : 0x5002; }
static void reply(uint32_t s, int st, const void *p, uint32_t n, int in_) { uint32_t h[12] = { htonl(3), htonl(s), 0, 0, 0, htonl((uint32_t)st), htonl(n) }; if (us < 0) return; struct iovec v[2] = { { h, 48 }, { (void *)(uintptr_t)p, in_ ? n : 0 } }; struct msghdr m = { .msg_iov = v, .msg_iovlen = 2 }; ssize_t k = sendmsg(us, &m, MSG_NOSIGNAL); size_t tot = 48 + v[1].iov_len; if (k >= 0 && (size_t)k < tot) { size_t o = (size_t)k; if (o < 48) { all(us, (uint8_t *)h + o, 48 - o, 1); o = 48; } all(us, (uint8_t *)(uintptr_t)p + (o - 48), tot - o, 1); } }
static int waiting(int e) { return in[e].a != in[e].b; }
static uint32_t give(int e, const void *p, uint32_t n) { urb_t u = in[e].q[in[e].a++ & 255]; if (n > u.n) n = u.n; reply(u.s, 0, p, n, 1); return n; }
static void detach(void) {
    if (us >= 0) { char b[16]; int f = open("/dev/g3/realsys/devices/platform/vhci_hcd.0/detach", O_WRONLY | O_CLOEXEC); int n = snprintf(b, sizeof b, "%d", port); if (f < 0 || write(f, b, (size_t)n) != n) say("detach: %s", strerror(errno)); if (f >= 0) close(f); shutdown(us, SHUT_RDWR); close(us); us = -1; }
    memset(in, 0, sizeof in); mode = OFF; t_gone = now();
}
static void attach(int m) {
    int s[2]; if (socketpair(AF_UNIX, SOCK_STREAM | SOCK_CLOEXEC, 0, s)) return; int big = 4 << 20; for (int i = 0; i < 2; i++) { setsockopt(s[i], SOL_SOCKET, SO_SNDBUFFORCE, &big, sizeof big); setsockopt(s[i], SOL_SOCKET, SO_RCVBUFFORCE, &big, sizeof big); }
    mode = m; port = (port + 1) & 7; char b[64]; int f = open("/dev/g3/realsys/devices/platform/vhci_hcd.0/attach", O_WRONLY | O_CLOEXEC); int n = snprintf(b, sizeof b, "%d %d %d 3", port, s[1], 0x10000 + port + 1); int ok = f >= 0 && write(f, b, (size_t)n) == n; if (!ok) say("attach: %s", strerror(errno)); if (f >= 0) close(f); close(s[1]); us = s[0]; if (!ok) { close(us); us = -1; mode = OFF; }
}
static void control(uint32_t s, const uint8_t *q, uint32_t len) {
    const int type = q[0], rq = q[1], val = q[2] | q[3] << 8, n = q[6] | q[7] << 8; uint8_t b[600]; int k = -1, v, p; ids(&v, &p);
    if (type == 0x80 && rq == 6 && val >> 8 == 1) { const uint8_t d[18] = { 18, 1, 0, 2, 0, 0, 0, 64, (uint8_t)v, (uint8_t)(v >> 8), (uint8_t)p, (uint8_t)(p >> 8), 0, 1, 1, 2, 0, 1 }; memcpy(b, d, k = 18); }
    else if (type == 0x80 && rq == 6 && val >> 8 == 6) { const uint8_t d[10] = { 10, 6, 0, 2, 0, 0, 0, 64, 1, 0 }; memcpy(b, d, k = 10); }
    else if (type == 0x80 && rq == 6 && val >> 8 == 2) {
        desc_n = 9; if (mode == BOOT) d_if(0, 0xff, 0, 0, 1, 0x81); else if (mode == FAST) d_if(0, 0xff, 0x42, 3, 1, 0x81);
        else for (int i = 0; i < 11; i++) d_if(i, 0xff, i == 6 ? 0x42 : 0, i == 6, i < 5 ? i + 1 : i == 5 ? 0 : i == 6 ? 6 : i + 1, 0x81 + i);       /* described: 6 and 10; the others are filled in */
        const uint8_t c[9] = { 9, 2, (uint8_t)desc_n, (uint8_t)(desc_n >> 8), mode == RUN ? 11 : 1, 1, 0, 0x80, 50 }; memcpy(desc, c, 9); memcpy(b, desc, (size_t)(k = desc_n));
    } else if (type == 0x80 && rq == 6 && val >> 8 == 3) { static const char *const t[] = { "", "Goggles 2 emulator", "Pretend radio" }; int i = val & 255; if (!i) { memcpy(b, "\4\3\11\4", 4); k = 4; } else if (i < 3) { k = 2; for (const char *c = t[i]; *c; c++) { b[k++] = (uint8_t)*c; b[k++] = 0; } b[0] = (uint8_t)k; b[1] = 3; } }
    else if ((type & 0x7f) < 3 && type & 0x80 && rq == 0) { b[0] = b[1] = 0; k = 2; } else if (type == 0x80 && rq == 8) { b[0] = 1; k = 1; } else if (!(type & 0x80) && (rq == 9 || rq == 11 || rq == 1 || rq == 3 || rq == 5)) k = 0;
    if (k < 0) { reply(s, -EPIPE, NULL, 0, 0); return; } if (k > n) k = n; if ((uint32_t)k > len) k = (int)len; reply(s, 0, b, (uint32_t)k, 1);
}

/* the boot loader and fastboot: answers in the order they were made */
static char ans[8][65]; static unsigned an, aw; static int step; static uint32_t want, got, sum, sum_want; static int seen_pkg, seen_norm; static uint8_t part4[4]; static unsigned p4;
static void answer(const char *f, ...) { va_list a; va_start(a, f); vsnprintf(ans[aw++ & 7], 65, f, a); va_end(a); }
static uint32_t le(const uint8_t *p) { uint32_t v; memcpy(&v, p, 4); return v; }
static void later(int m, int o, double s) { next_mode = m; next_own = o; t_next = now() + s; }
static void boot_out(const uint8_t *p, uint32_t n) {
    if (step == 0) { if (n == 4 && le(p) == 0x7c2a5260) { answer("D"); step = 1; } else say("boot loader: not the expected first word"); }
    else if (step == 1) { if (n == 16 && le(p) == 0x7c2a5242 && le(p + 12) == le(p) + le(p + 4) + le(p + 8)) { want = le(p + 4); sum_want = le(p + 8); got = sum = 0; p4 = 0; answer("J"); step = 2; } else say("boot loader: header wrong"); }
    else if (step == 2) { for (uint32_t i = 0; i < n; i++) { part4[p4++] = p[i]; if (p4 == 4) { sum += le(part4); p4 = 0; } } got += n; if (got >= want) { if (sum == sum_want && got == want) { answer("I"); say("boot loader: %u bytes taken", got); step = 3; later(FAST, 0, 1 * slowf); } else { say("boot loader: sum wrong"); step = 0; } } }
}
static void fast_out(const uint8_t *p, uint32_t n) {
    if (step == 1) { got += n; if (got >= want) { answer("OKAY"); step = 0; } return; }
    char c[65]; snprintf(c, sizeof c, "%.*s", (int)(n < 64 ? n : 64), (const char *)p); unsigned x;
    if (sscanf(c, "download:%8x", &x) == 1 && x) { want = x; got = 0; step = 1; answer("DATA%08x", x); }
    else if (!strncmp(c, "flash:modem-", 12) && got) { say("fastboot: %s, %u bytes", c + 6, got); if (!strcmp(c + 12, "package")) seen_pkg = 1; if (!strcmp(c + 12, "normal")) { seen_norm = 1; later(RUN, 1, 10 * slowf); } answer("OKAY"); got = 0; }
    else if (!strncmp(c, "getvar:", 7)) answer(!strcmp(c + 7, "product") ? "OKAYemulator" : "OKAY"); else answer("FAILunknown command");
}

/* the radio's shell: our small adb end, in rooms of its own (files, processes), with the radio's programs */
static pid_t box; static int ab = -1; static uint8_t *aq, *ao; static size_t aq_n, ao_n, ao_at; static uint8_t *ai; static size_t ai_n; static int skip; static size_t part_n;
static void put(const char *p, const char *s) { int f = open(p, O_WRONLY | O_CREAT | O_TRUNC | O_CLOEXEC, 0644); if (f >= 0) { (void)!write(f, s, strlen(s)); close(f); } }
static void room(int fd) {
    if (fork()) { int st; prctl(PR_SET_PDEATHSIG, SIGKILL); wait(&st); _exit(0); } prctl(PR_SET_PDEATHSIG, SIGKILL);
    mount(NULL, "/", NULL, MS_REC | MS_PRIVATE, NULL); const char *R = "/dev/g3/radio"; mkdir(R, 0755); if (mount("tmpfs", R, "tmpfs", 0, "mode=755") || chdir(R)) _exit(1); umask(0);
    static const char *const d[] = { "system", "sbin", "proc", "dev", "sys", "tmp", "data", "etc" }; for (int i = 0; i < 8; i++) mkdir(d[i], i == 5 ? 01777 : 0755); mount("/system", "system", NULL, MS_BIND, NULL); mount("proc", "proc", "proc", 0, NULL);
    static const char *const n[] = { "busybox", "pigeon_tune", "pigeon_iq_direct", "pigeon_raw4", "stop", "start", "mount" }; for (int i = 0; i < 7; i++) { char p[64]; snprintf(p, sizeof p, "sbin/%s", n[i]); symlink("/system/bin/g2radio", p); }
    static const char *const v[] = { "null", "zero", "urandom", "random" }; for (int i = 0; i < 4; i++) { char p[64], q[64]; snprintf(p, sizeof p, "/dev/%s", v[i]); snprintf(q, sizeof q, "dev/%s", v[i]); close(open(q, O_CREAT | O_WRONLY, 0666)); mount(p, q, NULL, MS_BIND, NULL); } symlink("/proc/self/fd", "dev/fd");
    put("rt", "950000\n"); mount("rt", "proc/sys/kernel/sched_rt_runtime_us", NULL, MS_BIND, NULL);       /* else the radio's shell would change the goggles' own number */
    if (chroot(".") || chdir("/")) _exit(1); setenv("PATH", "/sbin:/system/bin", 1); setenv("LD_PRELOAD", "/system/lib64/libg2radio.so", 1); dup2(fd, 3); fcntl(3, F_SETFD, 0); signal(SIGPIPE, SIG_DFL); execl("/system/bin/g3adbd", "radio-shell", "fd:3", (char *)NULL); _exit(1);
}
static void box_end(void) { if (box > 0) { char p[64]; snprintf(p, sizeof p, "/proc/%d/task/%d/children", box, box); int k = 0; FILE *f = fopen(p, "r"); if (f) { if (fscanf(f, "%d", &k) == 1 && k > 1) kill(k, SIGKILL); fclose(f); } kill(box, SIGKILL); waitpid(box, NULL, 0); box = 0; } if (ab >= 0) close(ab); ab = -1; aq_n = ao_n = ao_at = ai_n = part_n = 0; skip = 0; }
static void box_start(void) {
    int s[2]; box_end(); if (socketpair(AF_UNIX, SOCK_STREAM | SOCK_CLOEXEC, 0, s)) return; box = fork();
    if (!box) { prctl(PR_SET_PDEATHSIG, SIGKILL); signal(SIGCHLD, SIG_DFL); if (unshare(CLONE_NEWNS | CLONE_NEWPID)) { say("no room for the radio's shell: %s", strerror(errno)); _exit(1); } room(s[1]); }
    close(s[1]); ab = s[0]; fcntl(ab, F_SETFL, O_NONBLOCK);
}
static void shell_out(const uint8_t *p, uint32_t n) { if (n >= 24 && !memcmp(p, "CNXN", 4)) { aq_n = 0; part_n = 0; skip = 1; }       /* a new program at the other end: nothing meant for the last one */
    if (ao_at == ao_n) ao_at = ao_n = 0; ao = realloc(ao, ao_n + n); memcpy(ao + ao_n, p, n); ao_n += n; }
static void shell_in(void) {                                    /* whole messages out of the stream */
    static uint8_t b[65536]; ssize_t k; while (aq_n < 1 << 20 && (k = read(ab, b, sizeof b)) > 0) {
        ai = realloc(ai, ai_n + (size_t)k); memcpy(ai + ai_n, b, (size_t)k); ai_n += (size_t)k; size_t o = 0;
        while (ai_n - o >= 24) { size_t m = 24 + le(ai + o + 12); if (ai_n - o < m) break; if (!memcmp(ai + o, "CNXN", 4)) skip = 0; if (!skip) { aq = realloc(aq, aq_n + m); memcpy(aq + aq_n, ai + o, m); aq_n += m; } o += m; }
        memmove(ai, ai + o, ai_n - o); ai_n -= o;
    }
}
static void shell_give(void) { while (aq_n && waiting(7)) { size_t m = part_n ? part_n : 24; uint32_t len = part_n ? 0 : le(aq + 12), k = give(7, aq, (uint32_t)m); if (part_n) part_n -= k; else part_n = k == 24 ? len : 0; memmove(aq, aq + k, aq_n - k); aq_n -= k; } }

/* ---- what happens when ---- */
static int agent(void) { char v[PROP_VALUE_MAX] = ""; __system_property_get("dji.sdrs_agent_service", v); return v[0] != '0'; }
static int pin(void) { static int last = 1; char b[8] = ""; int f = open("/sys/class/gpio/gpio0/value", O_RDONLY | O_CLOEXEC); if (f >= 0) { if (read(f, b, 7) > 0 && (*b == '0' || *b == '1')) last = *b == '1'; close(f); } return last; }
static void sender_end(void) { if (sender >= 0) { close(sender); sender = -1; say("samples off after %llu transfers", (unsigned long long)sent); } out_n = out_at = 0; }
static void gone(void) { box_end(); sender_end(); detach(); an = aw = 0; step = 0; }
static void arrive(void) {
    int m = next_mode; next_mode = 0; if (mode != OFF) { gone(); if (m != OFF) { next_mode = m; t_next = now() + .5; return; } } if (m == OFF) return;
    if (m == RUN) { own = next_own; hooked = own && seen_pkg; hdvt = 1; pr[0] = pr[1] = 2656; tuned = 5470 + 2656 - 2283; t_agent = now(); box_start(); } else if (m == FAST) seen_pkg = seen_norm = 0;
    attach(m); say("%s%s", MODE[mode], m == RUN ? own ? hooked ? ", with the loaded program" : ", with the loaded program, but modem-package was not sent" : ", as after power-on" : "");
}
static void tick(void) {
    static int was = 1; int v = pin(), a = agent(); double t = now();
    if (!v && was) { say("switched off by gpio0"); gone(); next_mode = 0; }
    if (v && !was) { gone(); if (a) { later(RUN, 0, 23 * slowf); say("reset, the pretend DJI program loads it"); } else { later(BOOT, 0, 1 * slowf); say("reset, waits for a boot file"); } }
    was = v;
    if (v && a && !next_mode && (mode == BOOT || mode == FAST) && !own) { static double s; static int m; if (m != mode) { m = mode; s = t; } if (t - s > 3) { m = 0; gone(); later(RUN, 0, 20 * slowf); } }        /* DJI's program is back before anybody loaded something */
    if (mode == RUN) { if (a) t_agent = t; else if (t - t_agent > 45) { say("45 s without dji.sdrs_agent_service: reset"); gone(); later(BOOT, 0, 1 * slowf); } }
    if (next_mode && t >= t_next) arrive();
}
static void usb_in(void) {
    uint32_t h[12]; if (all(us, h, 48, 0)) { say("the USB driver hung up"); gone(); return; } for (int i = 0; i < 10; i++) h[i] = ntohl(h[i]);
    if (h[0] == 2) { int e = -1; for (int i = 1; i < 16; i++) for (unsigned k = in[i].a; k != in[i].b; k++) if (in[i].q[k & 255].s == h[5]) { for (unsigned j = k; j + 1 != in[i].b; j++) in[i].q[j & 255] = in[i].q[(j + 1) & 255]; in[i].b--; e = i; goto found; }
found:  /* A cancelled transfer is first given back as a finished, empty one, then the cancelling is answered with "nothing left to do". Given back by that answer itself, a transfer of more than 16 KB (the
         * kernel keeps those in pieces) crashes the kernel in vhci_recv_ret_unlink -> dma_direct_unmap_sg, and every program that uses the radio then hangs (6.8.0-166). */
        if (e >= 0) reply(h[5], -ECONNRESET, NULL, 0, 0);
        uint32_t r[12] = { htonl(4), htonl(h[1]), 0, 0, 0, 0 }; all(us, r, 48, 1); return; }
    const uint32_t s = h[1], ep = h[4], len = h[6]; const int dir = h[3] != 0;
    if (!ep) { uint8_t junkb[4096]; if (!dir) for (uint32_t l = len; l;) { uint32_t k = l < sizeof junkb ? l : sizeof junkb; if (all(us, junkb, k, 0)) return; l -= k; } control(s, (uint8_t *)&h[10], dir ? len : 0); return; }
    if (dir) { if (in[ep & 15].b - in[ep & 15].a >= 256) reply(s, -EPIPE, NULL, 0, 0); else in[ep & 15].q[in[ep & 15].b++ & 255] = (urb_t){ s, len }; return; }
    static uint8_t *b; static uint32_t cap; if (len > cap) b = realloc(b, cap = len); if (len && all(us, b, len, 0)) return;
    const int m = mode; if (m == BOOT && ep == 1) boot_out(b, len); else if (m == FAST && ep == 1) fast_out(b, len); else if (m == RUN && ep == 6) shell_out(b, len); reply(s, 0, NULL, len, 0);
}
static void asked(int l) {
    int c = accept4(l, NULL, NULL, SOCK_CLOEXEC); if (c < 0) return; struct timeval tv = { 1, 0 }; setsockopt(c, SOL_SOCKET, SO_RCVTIMEO, &tv, sizeof tv); char q[300], r[700] = "ok"; size_t n = 0; while (n < sizeof q - 1 && read(c, q + n, 1) == 1 && q[n] != '\n') n++; q[n] = 0; unsigned long a, b; int x, y;
    if (!strcmp(q, "send") || !strcmp(q, "send4")) { if (mode != RUN) { close(c); return; } sender_end(); sender = c; send_new = send_new4 = 1; four = q[4] == '4'; say("samples on, %s%s", rec_name, four ? ", four antennas" : ""); return; }
    if (!strcmp(q, "pair")) { if (!hooked) strcpy(r, "none"); else if (junk) strcpy(r, "junk"); else snprintf(r, sizeof r, "pair %d %d", pr[0], pr[1]); }
    else if (sscanf(q, "set %d %d", &x, &y) == 2) { pr[0] = x; pr[1] = y; snprintf(r, sizeof r, "pair %d %d", x, y); }
    else if (!strcmp(q, "go")) { if (hdvt) strcpy(r, "message device busy"); else { tuned = 5470 + pr[0] - 2283; strcpy(r, "search restarted"); say("tuned to %d MHz%s", tuned, abs(tuned - mhz) > 6 ? ", nothing but noise there" : ""); } }
    else if (sscanf(q, "peek %lx", &a) == 1) snprintf(r, sizeof r, "0x%08X", a == 0x0F800004 ? hooked ? 0x50494732 : 0 : a == 0x0F800008 ? junk : 0);
    else if (sscanf(q, "poke %lx %lx", &a, &b) == 2) { if (a == 0x0F800008) junk = (uint32_t)b; }
    else if (!strncmp(q, "svc ", 4)) { if (!strcmp(q, "svc stop dji_hdvt_gnd")) hdvt = 0; if (!strcmp(q, "svc start dji_hdvt_gnd")) hdvt = 1; }
    else if (sscanf(q, "channel %d", &x) == 1) { if (x < 5000 || x > 6100) strcpy(r, "MHz, for example 5917"); else { mhz = x; snprintf(r, sizeof r, "the signal is on %d MHz now", mhz); } }
    else if (!strncmp(q, "antennas", 8)) { float x4[4]; char *p = q + 8; int i = 0; for (; i < 4; i++) { while (*p == ' ') p++; if (!strncmp(p, "off", 3)) { x4[i] = -99; p += 3; } else { char *e; x4[i] = strtof(p, &e); if (e == p) break; p = e; } } if (i == 4) memcpy(snr, x4, sizeof snr); snprintf(r, sizeof r, "signal over noise, antennas 1 to 4: %.0f %.0f %.0f %.0f dB (-99 = off)", snr[0], snr[1], snr[2], snr[3]); }
    else if (!strcmp(q, "signal made-up")) { if (rec) { munmap((void *)(uintptr_t)rec, rec_n); free(rec_at); rec = NULL; rec4 = 0; } strcpy(rec_name, "made-up"); strcpy(r, "plays the made-up signal"); }
    else if (!strncmp(q, "signal ", 7)) { rec_i = 0; if (!load(q + 7, r, sizeof r)) snprintf(r, sizeof r, "plays %.180s, %u transfers, in a loop", rec_name, rec_k); }
    else if (!strcmp(q, "quick on")) { slowf = .1; strcpy(r, "waits are ten times shorter"); } else if (!strcmp(q, "quick off")) { slowf = 1; strcpy(r, "waits are as on real goggles"); }
    else if (!strcmp(q, "status")) snprintf(r, sizeof r, "USB: %s%s\nsignal: %.180s, on %d MHz\ntuned to: %d MHz\nsamples: %s, %llu transfers", MODE[mode], mode == RUN ? own ? ", loaded program" : ", as after power-on" : "", rec_name, mhz, tuned, sender >= 0 ? four ? "on, four antennas" : "on" : "off", (unsigned long long)sent);
    else strcpy(r, "radio                     what it is doing\nradio channel 5917        the MHz the signal is on; elsewhere there is noise\nradio signal FILE         plays a recording in Naco's format, in a loop;  radio signal made-up  goes back\nradio antennas 26 22 15 off   how strong each of the four antennas is, dB over the noise (for pigeon_raw4)\nradio quick on            reset and loading take a tenth of the time;  off  = as on real goggles");
    all(c, r, strlen(r), 1); close(c);
}
static int radio_main(void) {
    signal(SIGPIPE, SIG_IGN); struct sockaddr_un a; socklen_t al = where(&a); int l = socket(AF_UNIX, SOCK_STREAM | SOCK_CLOEXEC, 0); if (bind(l, (struct sockaddr *)&a, al) || listen(l, 16)) return 1;
    int r = open("/dev/urandom", O_RDONLY | O_CLOEXEC); (void)!read(r, &junk, 4); close(r); junk |= 0x100;                       /* what stands in the radio's memory after power-on */
    DIR *d = opendir("/tmp/inbox"); struct dirent *e; char why[300]; while (d && (e = readdir(d))) { int m; char p[300]; if (strncmp(e->d_name, "radio", 5) || !strstr(e->d_name, ".bin")) continue; snprintf(p, sizeof p, "/tmp/inbox/%s", e->d_name); if (load(p, why, sizeof why)) { say("%s", why); continue; } if (sscanf(e->d_name, "radio-%d", &m) == 1 && m > 5000 && m < 6100) mhz = m; say("plays %s on %d MHz", p, mhz); break; } if (d) closedir(d);
    later(RUN, 0, 6); double t = 0;
    for (;;) {
        double n = now(); if (n - t > .05) { tick(); t = n; if (!made && !rec && sender >= 0) make_signal(); }
        double w = .05; if (sender >= 0 && waiting(11)) { double x = due - now(); w = x < 0 ? 0 : x < w ? x : w; }
        struct pollfd f[4] = { { l, POLLIN, 0 }, { us, POLLIN, 0 }, { ab, (short)((aq_n < 1 << 20 ? POLLIN : 0) | (ao_n > ao_at ? POLLOUT : 0)), 0 }, { sender, POLLIN, 0 } }; struct timespec ts = { 0, (long)(w * 1e9) }; ppoll(f, 4, &ts, NULL);
        if (f[1].revents && us >= 0 && f[1].fd == us) usb_in();
        if (ab >= 0 && f[2].fd == ab && f[2].revents) { if (ao_n > ao_at) { ssize_t k = write(ab, ao + ao_at, ao_n - ao_at); if (k > 0) ao_at += (size_t)k; } shell_in(); if (f[2].revents & POLLHUP) { close(ab); ab = -1; say("the radio's shell ended"); } }
        shell_give(); while (an != aw && waiting(1) && (mode == BOOT || mode == FAST)) { const char *s = ans[an++ & 7]; give(1, s, (uint32_t)strlen(s)); }
        if (sender >= 0 && f[3].fd == sender && f[3].revents) sender_end();
        if (f[0].revents) asked(l);
        if (sender >= 0) {
            if (send_new) { send_new = 0; seq = 0; rec_i = 0; sent = 0; due = now(); out_n = out_at = 0; }
            for (int k = 0; k < 8 && waiting(11) && now() >= due; k++) { if (out_at == out_n) { if (now() - due > .25) due = now(); due += four ? next_four() : .0015 * next_record(); sent++; } out_at += give(11, out + out_at, (uint32_t)(out_n - out_at)); }       /* nobody collects: it waits. Up to a quarter of a second is made up for: drawing the window can hold the whole emulator that long */
        }
    }
}
int main(int c, char **v) {
    setvbuf(stdout, NULL, _IOLBF, 0); const char *me = base(v[0]);
    if (!strcmp(me, "busybox")) return busybox(c, v); if (!strcmp(me, "pigeon_tune")) return tune_main(c, v); if (!strcmp(me, "pigeon_iq_direct")) return iq_main(c, v, 0); if (!strcmp(me, "pigeon_raw4")) return iq_main(c, v, 1); if (!strcmp(me, "mount")) return mount_main(c, v);
    if (!strcmp(me, "stop") || !strcmp(me, "start")) return service_main(me, c, v); if (!strcmp(me, "fastboot")) return fastboot(c, v);
    if (!strcmp(me, "radio")) { char q[400] = "status", r[800]; if (c > 1) { q[0] = 0; for (int i = 1; i < c; i++) { strncat(q, i > 1 ? " " : "", sizeof q - strlen(q) - 1); strncat(q, v[i], sizeof q - strlen(q) - 1); } } if (ask(q, r, sizeof r)) { puts("the pretend radio does not run"); return 1; } puts(r); return 0; }
    return radio_main();
}
