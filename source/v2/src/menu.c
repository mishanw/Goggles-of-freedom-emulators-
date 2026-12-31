/* The emulator's stand-in for dji_gls_wm150, the FPV Goggles V2's menu program in DIY mode. Not DJI's code, words or pictures. It is started through WTFOS's real modloader, with WTFOS's real menu
 * code loaded into it, reads the menu from the same XML file that this code rewrites, and asks the same function what a press on OK does. That is how a mod's entry gets into it. */
#define _GNU_SOURCE
#include "../../src/gfx.h"
#include <fcntl.h>
#include <linux/input.h>
#include <poll.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <unistd.h>
#include <zlib.h>
int duss_hal_initialize(void *); int duss_hal_device_open(const char *, void *, void **); int duss_hal_device_start(void *, void *); int duss_hal_mem_alloc(void *, void **, uint32_t, uint32_t, uint32_t, uint32_t); int duss_hal_mem_map(void *, void **);
int duss_hal_display_open(void *, void **, int); int duss_hal_display_reset(void *); int duss_hal_display_port_enable(void *, int, int); int duss_hal_display_aquire_plane(void *, int, int8_t *); int duss_hal_display_push_frame(void *, int8_t, void *); int duss_hal_display_plane_blending_set(void *, int8_t, void *);
int duss_hal_attach_disp(void); int duss_hal_attach_ion_mem(void); uint32_t _ZN18GlassRacingTopMenu11onMenuInputEP9MMSWidgetP13MMSInputEvent(void *, void *, void *);
int v2_selected, v2_size;                                  /* libmmscore.so reads them */
#define W 1440
#define H 810
#define MENU_XML "/system/gui/xml/racing_top_menu.xml"
typedef struct { uint32_t *p; int w, h; } img_t; typedef struct { char title[80], icon[200], act[200], what[80]; img_t i[2]; } item_t; static item_t I[24]; static int ni, fpv;
static img_t png(const char *path) {                       /* small pictures, 8 bits a channel, not interlaced */
    img_t o = { 0 }; static uint8_t b[1 << 20]; int f = open(path, O_RDONLY); ssize_t n = f < 0 ? 0 : read(f, b, sizeof b); if (f >= 0) close(f); if (n < 60 || memcmp(b, "\211PNG\r\n", 6)) return o;
#define BE(q) ((uint32_t)(q)[0] << 24 | (uint32_t)(q)[1] << 16 | (uint32_t)(q)[2] << 8 | (q)[3])
    uint32_t w = BE(b + 16), h = BE(b + 20), ch = b[25] == 6 ? 4 : b[25] == 2 ? 3 : b[25] == 4 ? 2 : 1; const uint8_t *pal = 0, *tr = 0; uint32_t ntr = 0; if (b[24] != 8 || b[28] || !w || !h || w > 512 || h > 512) return o;
    uint8_t *z = malloc((size_t)n), *r = malloc((w * ch + 1) * h); size_t zn = 0; for (ssize_t a = 8; a + 12 <= n;) { uint32_t l = BE(b + a); if (l > (uint32_t)(n - a - 12)) break; if (!memcmp(b + a + 4, "IDAT", 4)) { memcpy(z + zn, b + a + 8, l); zn += l; } if (!memcmp(b + a + 4, "PLTE", 4)) pal = b + a + 8; if (!memcmp(b + a + 4, "tRNS", 4)) tr = b + a + 8, ntr = l; a += l + 12; }
    uLongf rn = (w * ch + 1) * h; if (uncompress(r, &rn, z, zn) == Z_OK && rn == (w * ch + 1) * h) {
        o.p = malloc(w * h * 4); o.w = (int)w; o.h = (int)h; uint32_t st = w * ch; for (uint32_t y = 0; y < h; y++) { uint8_t *l = r + y * (st + 1), *c = l + 1, *u = y ? c - st - 1 : 0;
            for (uint32_t x = 0; x < st; x++) { int A = x >= ch ? c[x - ch] : 0, B = u ? u[x] : 0, C = u && x >= ch ? u[x - ch] : 0, P = A + B - C, a = abs(P - A), bb = abs(P - B), cc = abs(P - C); c[x] = (uint8_t)(c[x] + (*l == 1 ? A : *l == 2 ? B : *l == 3 ? (A + B) / 2 : *l == 4 ? (a <= bb && a <= cc ? A : bb <= cc ? B : C) : 0)); }
            for (uint32_t x = 0; x < w; x++) { uint8_t *q = c + x * ch; uint32_t R, G, Q, a = 255; if (b[25] == 3) { if (!pal) break; R = pal[q[0] * 3]; G = pal[q[0] * 3 + 1]; Q = pal[q[0] * 3 + 2]; if (tr && q[0] < ntr) a = tr[q[0]]; } else if (ch >= 3) { R = q[0]; G = q[1]; Q = q[2]; if (ch == 4) a = q[3]; } else { R = G = Q = q[0]; if (ch == 2) a = q[1]; } o.p[y * w + x] = a << 24 | R << 16 | G << 8 | Q; } } }
    free(z); free(r); return o; }
static void value(const char *s, const char *e, const char *k, char *o, size_t n) { o[0] = 0; const char *p = s; size_t l = strlen(k); while ((p = strstr(p, k)) && p < e) { p += l; while (*p == ' ') p++; if (*p != '=') continue; p++; while (*p == ' ') p++; if (*p++ != '"') continue; const char *q = strchr(p, '"'); if (!q || q > e) return; size_t m = (size_t)(q - p); if (m >= n) m = n - 1; memcpy(o, p, m); o[m] = 0; return; } }
static void xml(void) {
    static char b[262144]; int f = open(MENU_XML, O_RDONLY); ssize_t n = f < 0 ? -1 : read(f, b, sizeof b - 1); if (n < 0) return; b[n] = 0; close(f);
    for (char *c; (c = strstr(b, "<!--"));) { char *e = strstr(c, "-->"); size_t l = e ? (size_t)(e + 3 - c) : strlen(c); memset(c, ' ', l); }
    for (char *p = b; ni < 24 && (p = strstr(p, "<menuitem"));) { char *e = strstr(p, "/>"); if (!e) break; item_t *i = &I[ni]; value(p, e, "widget.title.text", i->title, sizeof i->title); value(p, e, "widget.icon.image.name", i->icon, sizeof i->icon); value(p, e, "widget.icon.selimage.name", i->act, sizeof i->act); value(p, e, "widget.menubutton.data", i->what, sizeof i->what);
        for (int k = 0; k < 2; k++) { const char *q = k ? i->act : i->icon; if (!strncmp(q, "../../..", 8)) i->i[k] = png(q + 8); } if (i->title[0]) ni++; p = e; }
}
static void blit(cv_t *c, const img_t *m, int x, int y, int s) { if (m->p) for (int j = 0; j < s; j++) for (int i = 0; i < s; i++) { uint32_t p = m->p[(j * m->h / s) * m->w + i * m->w / s]; if (p >> 24) g_px(c, x + i, y + j, p, 1); } }
static double now(void) { struct timespec t; clock_gettime(CLOCK_MONOTONIC, &t); return (double)t.tv_sec + (double)t.tv_nsec / 1e9; }
int main(int argc, char **argv) {
    (void)argc; const char *me = strrchr(argv[0], '/'); fpv = !strncmp(me ? me + 1 : argv[0], "dji_glasses", 11); if (!fpv) xml(); v2_size = ni;
    struct { const char *n; void *a, *d, *o; } D[] = { { "/dev/dji_display", duss_hal_attach_disp, 0, 0 }, { "/dev/ion", duss_hal_attach_ion_mem, 0, 0 }, { 0, 0, 0, 0 } }; void *dd, *disp, *ion, *mem[2], *va[2]; int8_t pl = 1; uint32_t bl[6] = { 0 }; static uint32_t fr[2][32];
    if (duss_hal_initialize(D) || duss_hal_device_open(D[0].n, 0, &dd) || duss_hal_display_open(dd, &disp, 0) || duss_hal_display_reset(disp) || duss_hal_display_port_enable(disp, 3, 1) || duss_hal_device_open(D[1].n, 0, &ion) || duss_hal_device_start(ion, 0)) return 1;
    if (duss_hal_display_aquire_plane(disp, 6, &pl) || duss_hal_display_plane_blending_set(disp, pl, bl)) return 1;       /* start-up tries again */
    for (int i = 0; i < 2; i++) { if (duss_hal_mem_alloc(ion, &mem[i], W * H * 4, 0x400, 0, 0x17) || duss_hal_mem_map(mem[i], &va[i])) return 1; fr[i][3] = (uint32_t)(uintptr_t)mem[i]; fr[i][4] = 0x4e2c; fr[i][8] = W; fr[i][9] = H; fr[i][10] = W * 4; fr[i][12] = H; fr[i][13] = W * H * 4; fr[i][26] = 1; }
    int in = open("/dev/input/event0", O_RDONLY | O_NONBLOCK), open_ = 0, sel = 0, k = 0, dirty = 1; char msg[120] = ""; double until = 0; static uint32_t obj[512];      /* obj: room for the fields of DJI's menu object that WTFOS's code writes to */
    for (;;) {
        if (*msg && now() > until) { *msg = 0; dirty = 1; }
        if (dirty) { dirty = 0; cv_t c = { va[k], W, H }; for (int y = 0; y < H; y++) for (int x = 0; x < W; x++) c.p[y * W + x] = 0xff000000u | (uint32_t)(24 + y / 40) << 16 | (uint32_t)(28 + y / 30) << 8 | (uint32_t)(36 + y / 20);
            const int mx = open_ ? 880 : W / 2; g_mid(&c, &F32, mx, 300, "FPV Goggles V2 emulator", 0xffffffffu); g_mid(&c, &F25, mx, 350, fpv ? "FPV Drone mode. The menu of this mode is not imitated." : "DIY mode (Air Unit / Vista)", 0xffffcc00u); g_mid(&c, &F25, mx, 400, "Not DJI's menu: drawn for the emulator", 0xff9aa4abu); if (!open_ && !fpv) g_mid(&c, &F25, mx, 470, "OK or right: menu", 0xffb4bcc3u);
            g_text(&c, &F25, 40, H - 60, fpv ? "" : "CH 1    no Air Unit    battery 12.0 V", 0xffb4bcc3u);
            if (open_) { g_box(&c, 24, 24, 400, H - 110, 16, 0xf0101215u); for (int i = 0; i < ni && i < 9; i++) { int o = sel > 8 ? sel - 8 : 0, n = i + o, y = 40 + i * 72; if (n >= ni) break; if (n == sel) g_box(&c, 34, y, 380, 66, 12, 0xffffcc00u); uint32_t t = n == sel ? 0xff101215u : 0xffffffffu;
                    if (I[n].i[n == sel].p) blit(&c, &I[n].i[n == sel], 46, y + 9, 48); else g_box(&c, 54, y + 21, 24, 24, 6, n == sel ? 0xff3b4046u : 0xff565d65u); g_text(&c, &F25, 110, y + 18, I[n].title, t); } }
            if (*msg) { g_box(&c, 440, H - 150, 960, 56, 12, 0xff3b4046u); g_text(&c, &F25, 460, H - 138, msg, 0xffffffffu); }
            duss_hal_display_push_frame(disp, pl, fr[k]); k = !k; }
        struct pollfd p = { in, POLLIN, 0 }; poll(&p, 1, 200); struct input_event e;
        while (read(in, &e, sizeof e) == sizeof e) if (e.type == EV_KEY && e.value == 1 && !fpv) { dirty = 1; const int ok = e.code == 209, back = e.code == 200;
            if (!open_) { if (ok || e.code == 208) open_ = 1; } else if (e.code == 205) sel = (sel + 1) % (ni ? ni : 1); else if (e.code == 206) sel = (sel + ni - 1) % (ni ? ni : 1); else if (e.code == 207) open_ = 0;
            else if (ok || back) { v2_selected = sel; int ev[4] = { 1, ok ? 3 : 4, 0, 0 }; _ZN18GlassRacingTopMenu11onMenuInputEP9MMSWidgetP13MMSInputEvent(obj, obj, ev); if (back) open_ = 0; else if (I[sel].what[0]) { snprintf(msg, sizeof msg, "%s: DJI's page, not imitated", I[sel].title); until = now() + 3; } } }
    }
}
