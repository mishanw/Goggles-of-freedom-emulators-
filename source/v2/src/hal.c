/* The emulator's stand-in for libduml_hal.so of the DJI FPV Goggles V2 (32-bit). Only the calls that Tinker V2 and dji-moonlight-shim use; the frame layout is the one in
 * dji-moonlight-shim's public headers. None of DJI's code is in here. Layers go to shared memory, where g3panel draws them. Misuse goes to the kernel log as "g3: HAL MISUSE". */
#define _GNU_SOURCE
#include "../../src/planes.h"
#include <fcntl.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/file.h>
#include <sys/mman.h>
#include <sys/syscall.h>
#include <unistd.h>
#define API __attribute__((visibility("default")))
#define U32(p, o) (*(uint32_t *)((uint8_t *)(p) + (o)))
typedef struct { uint32_t magic; int fd; uint32_t len; void *va; uint32_t phys; } mem_t;
typedef struct { const char *name; void *attach, *detach, *obj; } desc_t;
typedef int (*pop_t)(void *, int8_t, void *, void *);
static plane_t *G; static int ready, lock_[PL_N] = { -1, -1, -1, -1, -1, -1, -1, -1 }, ionup, was_reset;
static struct { pop_t fn; void *user, *held; } cb[PL_N]; static uint32_t dev[3] = { 0x56320001, 0x56320002, 0x56320003 };
static void bad(const char *fmt, ...) {
    char b[400], n[64] = "?"; int c = open("/proc/self/comm", O_RDONLY | O_CLOEXEC); if (c >= 0) { ssize_t r = read(c, n, 63); if (r > 0) n[r - 1] = 0; close(c); }
    int k = snprintf(b, sizeof b, "<4>g3: HAL MISUSE by %s (pid %d): ", n, (int)getpid()); va_list a; va_start(a, fmt); k += vsnprintf(b + k, sizeof b - (size_t)k - 2, fmt, a); va_end(a); if (k > (int)sizeof b - 2) k = sizeof b - 2; b[k++] = '\n';
    int fd = open("/dev/kmsg", O_WRONLY | O_CLOEXEC); if (fd >= 0) { (void)!write(fd, b, (size_t)k); close(fd); }
}
static int map(void) {
    if (G) return 0; int fd = open(PL_PATH, O_RDWR | O_CREAT | O_CLOEXEC, 0666); if (fd < 0 || ftruncate(fd, (off_t)sizeof(plane_t) * PL_N)) return -1;
    void *m = mmap(NULL, sizeof(plane_t) * PL_N, PROT_READ | PROT_WRITE, MAP_SHARED, fd, 0); close(fd); if (m == MAP_FAILED) return -1; G = m; return 0;
}
API int duss_hal_attach_ion_mem(void) { return 0; }
API int duss_hal_detach_ion_mem(void) { return 0; }
API int duss_hal_attach_disp(void) { return 0; }
API int duss_hal_detach_disp(void) { return 0; }
API int duss_hal_initialize(desc_t *d) { if (!d) { bad("initialize without devices"); return -1; } for (; d->name; d++) if (!d->attach) { bad("initialize: %s has no attach function", d->name); return -1; } ready = 1; return map(); }
API int duss_hal_deinitialize(void) { ready = 0; return 0; }
API int duss_hal_device_open(const char *n, void *a, void **out) {
    (void)a; if (!ready) { bad("device_open before initialize"); return -1; } int i = !strcmp(n, "/dev/ion") ? 0 : !strcmp(n, "/dev/dji_display") ? 1 : -1; if (i < 0) { bad("unknown device %s", n); return -1; } *out = &dev[i]; return 0; }
API int duss_hal_device_start(void *d, void *a) { (void)a; if (d == &dev[0]) ionup = 1; return d ? 0 : -1; }
API int duss_hal_device_stop(void *d) { return d ? 0 : -1; }
API int duss_hal_device_close(void *d) { return d ? 0 : -1; }
static mem_t *mem(void *p, const char *who) { mem_t *m = p; if (!m || m->magic != 0x56326d65) { bad("%s with a bad buffer", who); return NULL; } return m; }
API int duss_hal_mem_alloc(void *d, void **out, uint32_t len, uint32_t align, uint32_t a, uint32_t flags) {
    static uint32_t next = 0x80000000u; (void)align; (void)a; (void)flags; if (d != &dev[0] || !ionup) { bad("mem_alloc: /dev/ion is not open and started"); return -1; }
    mem_t *m = calloc(1, sizeof *m); m->magic = 0x56326d65; m->len = (len + 4095u) & ~4095u; m->fd = (int)syscall(385 /* memfd_create */, "ion", 1); if (m->fd < 0 || ftruncate(m->fd, (off_t)m->len)) { free(m); return -1; } m->phys = next; next += m->len; *out = m; return 0; }
API int duss_hal_mem_map(void *p, void **va) { mem_t *m = mem(p, "mem_map"); if (!m) return -1; if (!m->va) { void *v = mmap(NULL, m->len, PROT_READ | PROT_WRITE, MAP_SHARED, m->fd, 0); if (v == MAP_FAILED) return -1; m->va = v; } *va = m->va; return 0; }
API int duss_hal_mem_get_phys_addr(void *p, uint32_t *x) { mem_t *m = mem(p, "mem_get_phys_addr"); if (!m) return -1; *x = m->phys; return 0; }      /* a made-up number */
API int duss_hal_mem_sync(void *p, int d) { (void)d; return mem(p, "mem_sync") ? 0 : -1; }
API int duss_hal_mem_sync_ext(void *p, int d, uint32_t off, uint32_t len) { (void)d; mem_t *m = mem(p, "mem_sync_ext"); if (!m) return -1; if (off > m->len || len > m->len - off) { bad("mem_sync_ext beyond the buffer (%u + %u of %u)", off, len, m->len); return -1; } return 0; }
API int duss_hal_mem_free(void *p) { mem_t *m = mem(p, "mem_free"); if (!m) return -1; if (m->va) munmap(m->va, m->len); close(m->fd); m->magic = 0; free(m); return 0; }
API int duss_hal_display_open(void *d, void **out, int f) { (void)f; if (d != &dev[1]) { bad("display_open on a wrong device"); return -1; } *out = &dev[2]; return 0; }
API int duss_hal_display_close(void *d, void **p) { (void)d; if (p) *p = NULL; return 0; }
API int duss_hal_display_reset(void *d) { if (d != &dev[2]) { bad("display_reset: wrong display"); return -1; } was_reset = 1; return 0; }
API int duss_hal_display_port_enable(void *d, int port, int on) { (void)on; if (d != &dev[2]) return -1; if (port != 3) bad("port_enable %d; the goggles' own screens are port 3", port); return 0; }
static int okp(void *d, int8_t p, const char *who, int own) { if (d != &dev[2] || p < 0 || p >= PL_N) { bad("%s: wrong display or plane %d", who, p); return 0; } if (own && lock_[p] < 0) { bad("%s: plane %d is not this program's", who, p); return 0; } return 1; }
API int duss_hal_display_aquire_plane(void *d, int type, int8_t *p) {
    if (!okp(d, *p, "aquire_plane", 0)) return -1; if (type != 6) bad("aquire_plane with type %d; Goggles V2 need 6", type); char n[64]; snprintf(n, sizeof n, "/dev/g3/plane%d.lock", *p); int fd = open(n, O_RDWR | O_CREAT | O_CLOEXEC, 0666);
    if (fd < 0 || flock(fd, LOCK_EX | LOCK_NB)) { if (fd >= 0) close(fd); bad("aquire_plane %d: another program has it. Is the DJI menu still running?", *p); return -16; }
    lock_[*p] = fd; G[*p].enabled = 0; G[*p].owner = (uint32_t)getpid(); return 0; }
API int duss_hal_display_release_plane(void *d, int8_t p) { if (!okp(d, p, "release_plane", 1)) return -1; G[p].enabled = 0; G[p].owner = 0; G[p].pushes++; close(lock_[p]); lock_[p] = -1; return 0; }
API int duss_hal_display_register_frame_cycle_callback(void *d, int8_t p, pop_t fn, void *u) { if (!okp(d, p, "frame callback", 1)) return -1; cb[p].fn = fn; cb[p].user = u; return 0; }
/* the offsets in cfg shift the picture on the real panel in a way we don't know: the picture is always drawn in place here */
API int duss_hal_display_plane_blending_set(void *d, int8_t p, void *cfg) { if (!okp(d, p, "blending_set", 1)) return -1; uint8_t *b = cfg; G[p].glb = 0; G[p].alpha = 255; G[p].order = b[9]; G[p].x = G[p].y = 0; return 0; }
API int duss_hal_display_push_frame(void *d, int8_t p, void *fr) {
    if (!okp(d, p, "push_frame", 1)) return -1; if (!was_reset) { static int t; if (!t++) bad("push_frame without display_reset"); }
    mem_t *m = mem((void *)(uintptr_t)U32(fr, 0x0c), "push_frame"); void *va; if (!m || duss_hal_mem_map(m, &va)) return -1; plane_t *g = &G[p];
    uint32_t k = !g->front, fmt = U32(fr, 0x10), w = U32(fr, 0x20), h = U32(fr, 0x24), st = U32(fr, 0x28), uv = U32(fr, 0x3c), rgb = fmt == 0x4e2c;
    if ((!rgb && fmt != 2) || w != 1440 || h != 810 || st != w * (rgb ? 4 : 1) || (uint64_t)st * h * (rgb ? 2 : 3) / 2 > m->len || (!rgb && uv != st * h)) { bad("push_frame: format %u, %u x %u, line %u, %u bytes. Known to work is 0x4e2c or 2, 1440 x 810", fmt, w, h, st, m->len); return -1; }
    const uint8_t *s = va; uint8_t *o = g->px[k]; if (rgb) memcpy(o, s, (size_t)st * h); else memcpy(o, s, (size_t)st * h * 3 / 2);
    g->f[k].fmt = rgb ? 1 : 2; g->f[k].w = w; g->f[k].h = h; g->f[k].stride = st; g->f[k].uv = uv; __sync_synchronize(); g->front = k; g->dpid = 0; g->enabled = 1; __sync_synchronize(); g->pushes++;
    void *old = cb[p].held; cb[p].held = fr; if (old && old != fr && cb[p].fn) cb[p].fn(d, p, old, cb[p].user); return 0; }
