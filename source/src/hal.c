/* The emulator's stand-in for DJI's libduml_hal.so: only the calls Tinkerglass's sources use, with the frame layout those
 * sources give. None of DJI's code is in here. Layers go to shared memory, where g3panel draws them.
 * Misuse that the real library is documented to punish is reported to the kernel log as "g3: HAL MISUSE". */
#define _GNU_SOURCE
#include "planes.h"
#include "buttons.h"
#include "vdec.h"
#include <errno.h>
#include <fcntl.h>
#include <pthread.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/file.h>
#include <sys/mman.h>
#include <sys/syscall.h>
#include <time.h>
#include <unistd.h>
#define API __attribute__((visibility("default")))
#define U32(p, o) (*(uint32_t *)((uint8_t *)(p) + (o)))
#define PTR(p, o) (*(void **)((uint8_t *)(p) + (o)))
typedef struct { uint32_t magic; int fd; size_t len; void *va; } mem_t;
typedef struct { uint32_t magic; int kind; } dev_t_;
typedef int (*pop_t)(void *, int8_t, void *, void *);
static plane_t *G; static int g_init, g_lock[PL_N] = { -1, -1, -1, -1, -1, -1, -1, -1 };
static struct { pop_t fn; void *user, *held; } g_cb[PL_N];
static pthread_mutex_t g_mu = PTHREAD_MUTEX_INITIALIZER;
static dev_t_ g_dev[3] = { { 0x67334456, 1 }, { 0x67334456, 2 }, { 0x67334456, 3 } }, g_disp = { 0x67334450, 3 };

static void bad(const char *fmt, ...) {
    char b[400], n[64] = "?"; int c = open("/proc/self/comm", O_RDONLY | O_CLOEXEC); if (c >= 0) { ssize_t r = syscall(__NR_read, c, n, 63); if (r > 0) n[r - 1] = 0; close(c); }
    int k = snprintf(b, sizeof b, "<4>g3: HAL MISUSE by %s (pid %d): ", n, (int)getpid()); va_list a; va_start(a, fmt); k += vsnprintf(b + k, sizeof b - (size_t)k - 2, fmt, a); va_end(a); b[k++] = '\n';
    int fd = open("/dev/kmsg", O_WRONLY | O_CLOEXEC); if (fd >= 0) { (void)!write(fd, b, (size_t)k); close(fd); }
}
void vdec_say(const char *w) { char b[400]; int k = snprintf(b, sizeof b, "<4>g3: video chip: %s\n", w), f = open("/dev/kmsg", O_WRONLY | O_CLOEXEC); if (f >= 0) { (void)!write(f, b, (size_t)k); close(f); } }
static int map(void) {
    if (G) return 0;
    int fd = open(PL_PATH, O_RDWR | O_CREAT | O_CLOEXEC, 0666); if (fd < 0) return -1;
    if (ftruncate(fd, (off_t)sizeof(plane_t) * PL_N)) { close(fd); return -1; }
    void *m = mmap(NULL, sizeof(plane_t) * PL_N, PROT_READ | PROT_WRITE, MAP_SHARED, fd, 0); close(fd);
    if (m == MAP_FAILED) return -1;
    G = m; return 0;
}
API int duss_hal_attach_ion_mem(void) { return 0; }
API int duss_hal_detach_ion_mem(void) { return 0; }
API int duss_hal_attach_disp(void) { return 0; }
API int duss_hal_detach_disp(void) { return 0; }
API int duss_hal_initialize(void *devs) { if (!devs) { bad("initialize without devices"); return -1; } g_init = 1; return map(); }
API int duss_hal_device_open(const char *n, void *a, void **out) {
    if (!g_init) { bad("device_open before initialize"); return -1; }
    if (!strcmp(n, "/dev/vdec0")) { int r = vdec_open(a); if (!r) *out = &g_dev[2]; return r; }
    int i = !strcmp(n, "/dev/ion0") ? 0 : !strcmp(n, "/dev/dji_display") ? 1 : -1; if (i < 0) { bad("unknown device %s", n); return -1; }
    *out = &g_dev[i]; return 0;
}
API int duss_hal_device_start(void *d, void *a) { if (!d) { bad("device_start(NULL)"); return -1; } return d == &g_dev[2] ? vdec_start(a) : 0; }
API int duss_hal_device_stop(void *d) { return d == &g_dev[2] ? vdec_stop() : d ? 0 : -1; }
API int duss_hal_device_close(void *d) { if (!d) { bad("device_close(NULL)"); return -1; } return d == &g_dev[2] ? vdec_close() : 0; }
API int g3_vdec_decstrm(void *d, void **q) { if (d != &g_dev[2]) { bad("vdec_decstrm on something that is not the video chip"); return -1; } return vdec_decstrm(q); }
API int duss_hal_mem_alloc(void *d, void **out, uint32_t len, uint32_t align, uint32_t a, uint32_t b) {
    (void)align; (void)a; (void)b; if (d != &g_dev[0]) { bad("mem_alloc on something that is not ion"); return -1; }
    mem_t *m = calloc(1, sizeof *m); m->magic = 0x67336d65; m->len = (len + 4095u) & ~4095u;
    m->fd = (int)syscall(__NR_memfd_create, "dmabuf", 1); if (m->fd < 0 || ftruncate(m->fd, (off_t)m->len)) { free(m); return -1; }
    *out = m; return 0;
}
static mem_t *mem(void *p, const char *who) { mem_t *m = p; if (!m || m->magic != 0x67336d65) { bad("%s with a bad buffer", who); return NULL; } return m; }
API int duss_hal_mem_map(void *p, void **va) {
    mem_t *m = mem(p, "mem_map"); if (!m) return -1;
    if (!m->va) { void *v = mmap(NULL, m->len, PROT_READ | PROT_WRITE, MAP_SHARED, m->fd, 0); if (v == MAP_FAILED) return -1; m->va = v; }
    *va = m->va; return 0;
}
API int duss_hal_mem_sync(void *p, uint32_t d) { (void)d; return mem(p, "mem_sync") ? 0 : -1; }
API int duss_hal_mem_free(void *p) { mem_t *m = mem(p, "mem_free"); if (!m) return -1; if (m->va) munmap(m->va, m->len); close(m->fd); m->magic = 0; free(m); return 0; }
API int duss_hal_display_open(void *d, void **out, uint8_t i) { (void)i; if (d != &g_dev[1]) { bad("display_open on a wrong device"); return -1; } *out = &g_disp; return 0; }
API int duss_hal_display_close(void *d, void **disp) { (void)d; if (!disp || !*disp) { bad("display_close(NULL)"); return -1; } *disp = NULL; return 0; }
static int okp(void *d, int8_t p, const char *who) { if (d != &g_disp || p < 0 || p >= PL_N) { bad("%s: wrong display or plane %d", who, p); return 0; } return 1; }
API int duss_hal_display_aquire_plane(void *d, uint8_t type, int8_t *p) {
    (void)type; if (!okp(d, *p, "aquire_plane")) return -1;
    char n[64]; snprintf(n, sizeof n, "/dev/g3/plane%d.lock", *p); int fd = open(n, O_RDWR | O_CREAT | O_CLOEXEC, 0666);
    if (fd < 0 || flock(fd, LOCK_EX | LOCK_NB)) { if (fd >= 0) close(fd); return -16; }     /* another program has it */
    g_lock[*p] = fd; G[*p].owner = (uint32_t)getpid(); G[*p].enabled = 0; return 0;
}
API int duss_hal_display_release_plane(void *d, int8_t p) {
    if (!okp(d, p, "release_plane")) return -1; if (g_lock[p] < 0) { bad("release_plane %d, not ours", p); return -1; }
    G[p].enabled = 0; G[p].owner = 0; G[p].pushes++; close(g_lock[p]); g_lock[p] = -1; return 0;
}
API int duss_hal_display_register_frame_cycle_callback(void *d, int8_t p, pop_t fn, void *u) { if (!okp(d, p, "frame callback")) return -1; g_cb[p].fn = fn; g_cb[p].user = u; return 0; }
API int duss_hal_display_plane_blending_set(void *d, int8_t p, void *cfg) {
    if (!okp(d, p, "blending_set")) return -1; if (g_lock[p] < 0) { bad("blending_set on plane %d, which this program does not own", p); return -1; }
    uint8_t *b = cfg; G[p].enabled = b[0]; G[p].glb = b[1]; G[p].alpha = U32(b, 4); G[p].order = b[9]; G[p].x = (int32_t)U32(b, 16); G[p].y = (int32_t)U32(b, 20); G[p].pushes++; return 0;
}
/* one small leaf at the start, as the real one is: core.display replaces its first instruction */
API __attribute__((noinline, aligned(64))) int duss_hal_display_push_frame(void *d, int8_t p, void *fr);
static __attribute__((noinline)) int push(void *d, int8_t p, void *fr) {
    if (!okp(d, p, "push_frame")) return -1; if (g_lock[p] < 0) { bad("push_frame on plane %d, which this program does not own", p); return -1; }
    mem_t *m = mem(PTR(fr, 0x20), "push_frame"); if (!m) return -1;
    void *va; duss_hal_mem_map(m, &va); plane_t *g = &G[p]; uint32_t k = !g->front, fmt = U32(fr, 0x28), w = U32(fr, 0x38), h = U32(fr, 0x3c), st = U32(fr, 0x40), uv = U32(fr, 0x60);
    static int g2 = -1; if (g2 < 0) g2 = is_g2();
    if (g2 && fmt == 2) { uint32_t u = U32(fr, 0x54); if (u) uv = u; else if (uv) { static int told; if (!told++) bad("push_frame: the colour part's place is given at +0x60 as on Goggles 3; Goggles 2's library reads it at +0x54 (Naco's findings), so colours may be wrong on real ones"); } }
    size_t len = fmt == 2 ? (size_t)uv + (size_t)st * h / 2 : (size_t)st * h;
    if (!w || w > 1920 || !h || h > 1080 || len > m->len || len > PL_BYTES || (fmt == 2 && uv < st * h)) { bad("push_frame: a frame that does not fit its buffer (%ux%u, stride %u, %zu of %zu bytes)", w, h, st, len, m->len); return -1; }
    /* the same frame pushed again: the real panel reads the program's own memory at every refresh, so does ours from here on */
    static struct { mem_t *m; int fd; } last[PL_N]; const int same = g2 && fmt == 2 && last[p].m == m && last[p].fd == m->fd; last[p].m = m; last[p].fd = m->fd;
    if (same) { if (!g->dpid) { g->dfd = (uint32_t)m->fd; g->dlen = (uint32_t)m->len; g->dgen++; __sync_synchronize(); g->dpid = (uint32_t)getpid(); } }
    else { memcpy(g->px[k], va, len); g->f[k].fmt = fmt; g->f[k].w = w; g->f[k].h = h; g->f[k].stride = st; g->f[k].uv = uv; __sync_synchronize(); g->front = k; g->dpid = 0; }
    __sync_synchronize(); g->pushes++;
    pthread_mutex_lock(&g_mu); void *old = g_cb[p].held; g_cb[p].held = fr; pthread_mutex_unlock(&g_mu);
    if (old && old != fr && g_cb[p].fn) g_cb[p].fn(d, p, old, g_cb[p].user);                 /* the frame before comes back */
    return 0;
}
int duss_hal_display_push_frame(void *d, int8_t p, void *fr) { __asm__ volatile("nop"); return push(d, p, fr); }
/* ---- the panel's timing: one for all programs, as in the real driver ---- */
static const uint32_t TIM3[13] = { 237600, 1920, 2040, 2084, 2112, 0, 1080, 1088, 1090, 1125, 0, 0, 0 },
    TIM2[13] = { 237600, 1920, 2040, 2084, 2135, 0, 1080, 1096, 1098, 1112, 0, 0, 0 },     /* Goggles 2: 100.08 Hz, read from a real one by Naco */
    TIMN[13] = { 148500, 1920, 2008, 2052, 2200, 0, 1080, 1084, 1089, 1125, 0, 0, 0 };     /* N3: 60 Hz; the numbers are a normal 1080p60 screen's, our guess */
static int64_t ns(void) { struct timespec t; clock_gettime(CLOCK_MONOTONIC, &t); return (int64_t)t.tv_sec * 1000000000 + t.tv_nsec; }
static int64_t period(const uint32_t *w) { return w[0] && w[4] && w[9] ? (int64_t)w[4] * w[9] * 1000000 / w[0] : 0; }
/* own != 0: the numbers in w; else the panel's own mode. A change waits for the refresh in progress, and the first one after it lasts longer: about 7.5 ms on a real Goggles 2, 2 ms more when lines are taken away (Naco's measurements) */
static void tim_put(const uint32_t *w, int own, uint32_t mode) {
    int l = open("/dev/g3/timing.lock", O_RDWR | O_CREAT | O_CLOEXEC, 0666); if (l >= 0) flock(l, LOCK_EX);
    tim_t *t = TIM(G); int64_t n = ns(), per = is_g2() || is_n3() ? period(w) : 16683350, base; uint32_t old = t->w[9]; int same = t->n && per == t->per;
    if (own >= 0 || !t->n) {
        __atomic_add_fetch(&t->seq, 1, __ATOMIC_SEQ_CST);
        if (!t->n) { t->prev = t->t0 = 0; t->per = per; }
        else if (!same) { base = n < t->prev ? t->prev : n < t->t0 ? t->t0 : t->per > 0 ? t->t0 + ((n - t->t0) / t->per + 1) * t->per : n; t->prev = base; t->t0 = base + per + (w[9] < old ? 9520000 : 7500000); t->per = per; }
        for (int i = 0; i < 13; i++) t->w[i] = w[i];
        t->mode = mode; t->n++; __atomic_add_fetch(&t->seq, 1, __ATOMIC_SEQ_CST);
    }
    if (l >= 0) close(l);
}
static int tim_get(tim_t *o) {
    if (map()) return -1; if (!TIM(G)->n) tim_put(is_g2() ? TIM2 : is_n3() ? TIMN : TIM3, -1, is_g2() ? 2011 : 0);
    for (int i = 0; i < 100000; i++) { uint32_t a = __atomic_load_n(&TIM(G)->seq, __ATOMIC_ACQUIRE); memcpy(o, TIM(G), sizeof *o); __sync_synchronize(); if (!(a & 1) && a == TIM(G)->seq) break; }
    return 0;
}
API int duss_hal_display_wait_sync_signal(void *d) {
    (void)d; tim_t t; if (tim_get(&t)) return -1; int64_t n = ns(), to;
    if (t.per <= 0) { usleep(100000); return -1; }
    to = n < t.prev ? t.prev : n < t.t0 ? t.t0 : t.t0 + ((n - t.t0) / t.per + 1) * t.per;
    struct timespec s = { to / 1000000000, (long)(to % 1000000000) }; while (clock_nanosleep(CLOCK_MONOTONIC, TIMER_ABSTIME, &s, NULL) == EINTR) { } return 0;
}
API int duss_hal_display_output_ctrl(void *d, int on) { (void)d; (void)on; return 0; }
API int duss_hal_display_timing_detail_get(void *d, void *w) { (void)d; tim_t t; if (tim_get(&t)) return -1; memcpy(w, (void *)t.w, sizeof t.w); return 0; }
API int duss_hal_display_timing_detail_set(void *d, void *w) { (void)d; tim_t t; uint32_t v[13]; if (tim_get(&t)) return -1; memcpy(v, w, sizeof v); if (!period(v)) bad("panel timing 0 Hz: the real panel stands still"); tim_put(v, 1, is_g2() ? 1920 : 1000); return 0; }     /* 1920: read once by Naco on a real Goggles 2 */
API int duss_hal_display_timing_get(void *d, void *w) { (void)d; tim_t t; if (tim_get(&t)) return -1; *(uint32_t *)w = t.mode; return 0; }
API int duss_hal_display_timing_set(void *d, void *w) {
    (void)d; tim_t t; if (tim_get(&t)) return -1; uint32_t m = *(uint32_t *)w; if (m == 1000 || (is_g2() && m == 1920)) { bad("panel mode %u set without numbers: 0 Hz, the real panel stands still", m); return 0; }
    tim_put(is_g2() ? TIM2 : is_n3() ? TIMN : TIM3, 0, m); return 0;
}
