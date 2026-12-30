/* The emulator's stand-in for libduml_fb.so of Goggles 2: picture memory with a filled-in frame record. The places in the record are those that Naco's viewer checks:
 * +0x28 format, +0x38 width, +0x3c height, +0x40 stride, +0x54 where the colour part starts, +0x80 number of parts. None of DJI's code is in here. */
#include <stdint.h>
#include <string.h>
#define API __attribute__((visibility("default")))
#define U32(p, o) (*(uint32_t *)((uint8_t *)(p) + (o)))
extern int duss_hal_initialize(void *), duss_hal_device_open(const char *, void *, void **), duss_hal_mem_alloc(void *, void **, uint32_t, uint32_t, uint32_t, uint32_t), duss_hal_mem_map(void *, void **), duss_hal_mem_free(void *);
static void *ion;
API int fb_mem_init(void) { static void *none[8]; return ion ? 0 : duss_hal_initialize(none) ? -1 : duss_hal_device_open("/dev/ion0", 0, &ion); }
API void *fb_mem_alloc_with_info(void *ctx, uint32_t w, uint32_t h, uint32_t fmt, int align, int a, uint32_t b, void *fr) {
    (void)ctx; (void)a; (void)b; if (!ion || !fr || !w || !h || w > 4096 || h > 4096 || align < 1) return 0;
    uint32_t al = (uint32_t)align, st = ((fmt == 1 ? w * 4 : w) + al - 1) / al * al, len = fmt == 2 ? st * h * 3 / 2 : st * h; void *m, *va; if (duss_hal_mem_alloc(ion, &m, len, 4096, 0, 0) || duss_hal_mem_map(m, &va)) return 0;
    memset(fr, 0, 0x100); memcpy((uint8_t *)fr + 0x20, &m, sizeof m); U32(fr, 0x28) = fmt; U32(fr, 0x38) = w; U32(fr, 0x3c) = h; U32(fr, 0x40) = st; U32(fr, 0x80) = 1;
    if (fmt == 2) { U32(fr, 0x50) = st; U32(fr, 0x54) = st * h; U32(fr, 0x80) = 2; }
    return va;
}
API int fb_mem_free(void *part) { void *m; memcpy(&m, part, sizeof m); return m ? duss_hal_mem_free(m) : -1; }
