/* The emulator's panel: draws the layers of shared memory onto the emulated graphics card, bottom to top. When the card's screen is wider than
 * the goggles' picture, the space on the right holds the goggles' buttons, to press with the mouse, and a list of the keys. */
#include "gfx.h"
#include "planes.h"
#include "buttons.h"
#include <errno.h>
#include <fcntl.h>
#include <linux/fb.h>
#include <poll.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/ioctl.h>
#include <sys/mman.h>
#include <time.h>
#include <unistd.h>
#define W 1920
#define H 1080
static uint32_t out[W * H], was[W * H]; static uint8_t chg[H + 1];
static inline int cl(int v) { return v < 0 ? 0 : v > 255 ? 255 : v; }
static double now(void) { struct timespec t; clock_gettime(CLOCK_MONOTONIC, &t); return (double)t.tv_sec + (double)t.tv_nsec / 1e9; }

/* ---- the strip with the buttons: laid out for 320 x 720, drawn k times as large ---- */
enum { B_UP, B_RIGHT, B_DOWN, B_LEFT, B_OK, B_BACK, B_POWER, B_N };
static const struct { int dev, code, from; } B[B_N] = { { BT_STICK, 108, KEY_UP }, { BT_STICK, 105, KEY_RIGHT }, { BT_STICK, 103, KEY_DOWN }, { BT_STICK, 106, KEY_LEFT }, { BT_KEYS, 28, KEY_ENTER }, { BT_KEYS, 158, KEY_ESC }, { -1, 0, 0 } };
#define CX 160
#define CY 168
#define BR 112
#define OR 44
static cv_t strip; static int down[B_N], mouse = -1, g2, fx0 = -1, fy0; static double held;      /* g2: Goggles 2, a touchpad in place of the button; fx0, fy0: the finger on it */
#define PX0 40
#define PY0 48
#define PS 240                                             /* the touchpad: 240 x 240 */
static int hit(float x, float y) {
    if (g2) { for (int i = 0; i < 4; i++) { float a = x - CX - (float[]){ 0, 98, 0, -98 }[i], b = y - CY - (float[]){ -98, 0, 98, 0 }[i]; if (a * a + b * b < 21 * 21) return i; } if (x >= PX0 && x < PX0 + PS && y >= PY0 && y < PY0 + PS) return B_OK; goto low; }
    float a = x - CX, b = y - CY, r = sqrtf(a * a + b * b);
    if (r <= OR) return B_OK; if (r <= BR + 6) return fabsf(a) > fabsf(b) ? a > 0 ? B_RIGHT : B_LEFT : b > 0 ? B_DOWN : B_UP;
low:
    if (y >= 300 && y < 348) return x >= 24 && x < 152 ? B_BACK : x >= 168 && x < 296 ? B_POWER : -1;
    return -1;
}
static void strip_draw(void) {
    float k = (float)strip.h / 720; const font_t *f = k > 1.3f ? &F25 : &F17; cv_t *c = &strip; for (int i = 0; i < c->w * c->h; i++) c->p[i] = 0xff24272bu;
#define N(v) ((int)((v) * k))
    if (g2) {
        g_mid(c, f, N(CX), N(16), "Touchpad", 0xffffffffu); g_box(c, N(PX0 - 4), N(PY0 - 4), N(PS + 8), N(PS + 8), 26 * k, 0xff0c0d0fu); g_box(c, N(PX0), N(PY0), N(PS), N(PS), 22 * k, 0xff3b4046u);
        for (int i = 0; i < 4; i++) { float x = (float)CX + (float[]){ 0, 98, 0, -98 }[i], y = (float)CY + (float[]){ -98, 0, 98, 0 }[i]; g_disc(c, x * k, y * k, 19 * k, down[i] ? 0xffb08c00u : 0xff565d65u); g_arrow(c, x * k, y * k, 9 * k, i, 0xffffffffu); }
        if (fx0 >= 0) g_disc(c, (float)fx0 * k, (float)fy0 * k, 13 * k, 0xffffcc00u); else if (down[B_OK]) g_disc(c, CX * k, CY * k, 13 * k, 0xffffcc00u); else { g_mid(c, f, N(CX), N(CY) - f->h, "drag: swipe", 0xffb4bcc3u); g_mid(c, f, N(CX), N(CY), "click: tap, OK", 0xffb4bcc3u); }
        goto rest;
    }
    g_mid(c, f, N(CX), N(16), is_n3() ? "5D button" : "Multifunction button", 0xffffffffu);
    g_disc(c, CX * k, CY * k, (BR + 4) * k, 0xff0c0d0fu); g_disc(c, CX * k, CY * k, BR * k, 0xff3b4046u);
    for (int j = N(CY - BR); j < N(CY + BR); j++) for (int i = N(CX - BR); i < N(CX + BR); i++) { float x = (float)i / k, y = (float)j / k, a = x - CX, b = y - CY; if (a * a + b * b > (BR - 1) * (BR - 1)) continue; int h = hit(x, y); if (h >= 0 && h < 4 && down[h]) c->p[j * c->w + i] = 0xffb08c00u; else if (fabsf(fabsf(a) - fabsf(b)) < 1.4f) c->p[j * c->w + i] = 0xff24272bu; }
    static const int dx[] = { 0, 1, 0, -1 }, dy[] = { -1, 0, 1, 0 }; for (int i = 0; i < 4; i++) g_arrow(c, (float)(CX + 78 * dx[i]) * k, (float)(CY + 78 * dy[i]) * k, 14 * k, i, 0xffffffffu);
    g_disc(c, CX * k, CY * k, (OR + 3) * k, 0xff0c0d0fu); g_disc(c, CX * k, CY * k, OR * k, down[B_OK] ? 0xffb08c00u : 0xff565d65u); g_mid(c, f, N(CX), N(CY) - f->h / 2, "OK", 0xffffffffu);
rest:
    for (int i = 0; i < 2; i++) { g_box(c, N(24 + 144 * i), N(300), N(128), N(48), 14 * k, down[B_BACK + i] ? 0xffb08c00u : 0xff3b4046u); g_mid(c, f, N(88 + 144 * i), N(324) - f->h / 2, i ? "Power" : "BACK", 0xffffffffu); }
    static const char *const L3[][2] = { { "Keys", "" }, { "Arrow keys", "up, down, left, right" }, { "Enter", "OK" }, { "Esc", "BACK" }, { "Ctrl+Alt+G", "free the mouse" }, { "", "" },
        { "On the home screen", "" }, { "OK or right", "menu" }, { "Up", "camera settings" }, { "Down", "shortcuts" }, { "Left", "Tinkerglass" }, { "", "" }, { "Mouse", "" }, { "Click", "buttons and menu" }, { "Power", "hold 2 s: off" } }, *const L2[][2] = { { "Keys", "" }, { "Arrow keys", "swipe" }, { "Enter", "tap = OK" }, { "Esc", "BACK" }, { "Ctrl+Alt+G", "free the mouse" }, { "", "" },
        { "On the home screen", "" }, { "Right", "menu" }, { "Up", "camera settings" }, { "Down", "shortcuts" }, { "BACK", "Tinkerglass" }, { "", "" }, { "Mouse", "" }, { "Right-click", "two-finger tap" }, { "Power", "hold 2 s: off" } };
    const char *const (*L)[2] = g2 ? L2 : L3; _Static_assert(sizeof L2 == sizeof L3, "as many lines");
    int y = 366; for (size_t i = 0; i < sizeof L3 / sizeof L3[0]; i++) { if (!*L[i][0]) { y += 9; continue; } int t = !*L[i][1]; g_text(c, f, N(16), N(y), L[i][0], t ? 0xffffcc00u : 0xffffffffu); g_text(c, f, N(126), N(y), L[i][1], 0xffb4bcc3u); y += 23; }
}
static int input(const char *part) {
    for (int i = 0; i < 20; i++) { char p[64], n[80] = ""; snprintf(p, sizeof p, "/dev/input/event%d", i); int f = open(p, O_RDONLY | O_NONBLOCK | O_CLOEXEC); if (f < 0) continue; ioctl(f, EVIOCGNAME(sizeof n - 1), n); if (strstr(n, part)) return f; close(f); }
    return -1;
}
static int pipe_ = -1;
static void ev(int dev, int type, int code, int v) { if (pipe_ < 0) pipe_ = open(BT_PIPE, O_WRONLY | O_NONBLOCK | O_CLOEXEC); bt_t m = { dev, type, code, v }; (void)!write(pipe_, &m, sizeof m); }
static void finger(int x, int y, int v) {                  /* the mouse's finger on the touchpad: v 1 down, 2 moves, 0 up */
    static int id = 1; int X = (x - PX0) * PAD_MAX / PS, Y = (y - PY0) * PAD_MAX / PS; X = X < 0 ? 0 : X > PAD_MAX ? PAD_MAX : X; Y = Y < 0 ? 0 : Y > PAD_MAX ? PAD_MAX : Y;
    if (v == 1) { ev(BT_PAD, EV_ABS, ABS_MT_SLOT, 0); ev(BT_PAD, EV_ABS, ABS_MT_TRACKING_ID, id++ & 0xffff); ev(BT_PAD, EV_KEY, BTN_TOUCH, 1); }
    if (v) { ev(BT_PAD, EV_ABS, ABS_MT_POSITION_X, X); ev(BT_PAD, EV_ABS, ABS_MT_POSITION_Y, Y); fx0 = PX0 + X * PS / PAD_MAX; fy0 = PY0 + Y * PS / PAD_MAX; } else { ev(BT_PAD, EV_ABS, ABS_MT_TRACKING_ID, -1); ev(BT_PAD, EV_KEY, BTN_TOUCH, 0); fx0 = -1; }
    ev(BT_PAD, EV_SYN, 0, 0);
}
static void button(int b, int v) { down[b] = v;
    if (g2 && b < B_BACK) { if (v) ev(BT_GESTURE, 0, b, 0); return; }
    if (g2 && b == B_BACK) { ev(BT_KEYS, EV_KEY, G2_BACK, v); ev(BT_KEYS, EV_SYN, 0, 0); return; }
    if (B[b].dev >= 0) { ev(B[b].dev, EV_KEY, B[b].code, v); ev(B[b].dev, EV_SYN, 0, 0); } else held = v ? now() : 0; }

int main(void) {
    g2 = is_g2(); int fb = -1; while ((fb = open("/dev/fb0", O_RDWR)) < 0) usleep(200000);
    struct fb_var_screeninfo v; struct fb_fix_screeninfo fx; ioctl(fb, FBIOGET_VSCREENINFO, &v); ioctl(fb, FBIOGET_FSCREENINFO, &fx);
    uint8_t *m = mmap(0, fx.smem_len, PROT_READ | PROT_WRITE, MAP_SHARED, fb, 0); if (m == MAP_FAILED) { perror("fb"); return 1; }
    int p = open(PL_PATH, O_RDWR | O_CREAT, 0666); if (ftruncate(p, (off_t)sizeof(plane_t) * PL_N)) return 1;
    plane_t *G = mmap(0, sizeof(plane_t) * PL_N, PROT_READ | PROT_WRITE, MAP_SHARED, p, 0); uint32_t seen[PL_N] = { 0 }, dead[PL_N] = { 0 };
    static struct { uint8_t *p; uint32_t gen, len; } dir[PL_N];       /* buffers of programs, drawn straight from there */
    static const int order[] = { 4, 5, 6, 7, 0, 1, 3, 2 };                 /* the video layer lies under the menu's */
    int sw = (int)v.xres, sh = (int)v.yres, pw = sh * 16 / 9, st = sw - pw >= sh / 3 ? sw - pw : 0, redraw = st > 0, moved = 0, tx = 0, ty = 0, lx = -1, ly = -1, id = 1, touch = 0, fresh = 0;
    if (st) strip = (cv_t){ malloc((size_t)st * (size_t)sh * 4), st, sh };
    static int xi[W], xf[W]; float sc = (float)H / (float)sh; int own = !st && sw == W && sh == H;             /* own: one dot of the goggles is one dot here */
    for (int x = 0; x < pw && x < W; x++) { float q = ((float)x + .5f) * sc - .5f; if (q < 0) q = 0; xi[x] = (int)q; xf[x] = (int)((q - (float)xi[x]) * 256); if (xi[x] > W - 2) { xi[x] = W - 2; xf[x] = 256; } }
    struct pollfd f[2] = { { -1, POLLIN, 0 }, { -1, POLLIN, 0 } }; double look = 0;
    int pic = 0;                                           /* Goggles 2: the finger was put down on the picture (a mod's page), which then counts as the touchpad */
#define FX (pic ? PX0 + tx * PS / pw : (tx - pw) * 720 / sh)
#define FY (pic ? PY0 + ty * PS / sh : ty * 720 / sh)
    for (;;) {
        if (st && (f[0].fd < 0 || f[1].fd < 0) && now() > look) { look = now() + 1; if (f[0].fd < 0) f[0].fd = input("Tablet"); if (f[1].fd < 0) f[1].fd = input("Keyboard"); }
        poll(f, 2, 15); struct input_event e;
        while (f[1].fd >= 0 && read(f[1].fd, &e, sizeof e) == sizeof e) if (e.type == EV_KEY && e.value != 2) for (int i = 0; i < B_POWER; i++) if (B[i].from == e.code) { down[i] = e.value; redraw = 1; }
        while (f[0].fd >= 0 && read(f[0].fd, &e, sizeof e) == sizeof e) {
            if (e.type == EV_ABS && e.code == ABS_X) { tx = (int)((int64_t)e.value * sw / 32768); moved = 1; }
            else if (e.type == EV_ABS && e.code == ABS_Y) { ty = (int)((int64_t)e.value * sh / 32768); moved = 1; }
            else if (e.type == EV_REL && e.code == REL_WHEEL && e.value) { int b = e.value > 0 ? B_UP : B_DOWN; button(b, 1); button(b, 0); down[b] = 0; }
            else if (g2 && e.type == EV_KEY && e.code == BTN_RIGHT && e.value == 1) ev(BT_GESTURE, 0, G_TWO, 0);
            else if (e.type == EV_KEY && e.code == BTN_LEFT) {
                if (g2 && e.value && tx < pw && (!G[5].enabled || (G[5].glb && !G[5].alpha))) { pic = 1; mouse = B_OK; finger(FX, FY, 1); redraw = 1; }
                else if (e.value && tx >= pw) { pic = 0; mouse = hit((float)(tx - pw) * 720 / (float)sh, (float)ty * 720 / (float)sh); if (g2 && mouse == B_OK) finger(FX, FY, 1); else if (mouse >= 0) button(mouse, 1); redraw = 1; }
                else if (e.value) { ev(BT_TOUCH, EV_ABS, ABS_MT_POSITION_X, (int)((float)tx * sc)); ev(BT_TOUCH, EV_ABS, ABS_MT_POSITION_Y, (int)((float)ty * sc)); ev(BT_TOUCH, EV_ABS, ABS_MT_TRACKING_ID, id++ & 0xffff); ev(BT_TOUCH, EV_KEY, BTN_TOUCH, 1); ev(BT_TOUCH, EV_SYN, 0, 0); touch = 1; }
                else { if (g2 && mouse == B_OK) { if (moved) finger(FX, FY, 2); moved = 0; finger(0, 0, 0); } else if (mouse >= 0) button(mouse, 0); if (touch) { ev(BT_TOUCH, EV_ABS, ABS_MT_TRACKING_ID, -1); ev(BT_TOUCH, EV_KEY, BTN_TOUCH, 0); ev(BT_TOUCH, EV_SYN, 0, 0); } touch = 0; mouse = -1; redraw = 1; }
            }
        }
        if (moved && fx0 >= 0) { finger(FX, FY, 2); redraw = 1; }
        else if (moved && (tx != lx || ty != ly) && tx < pw) { lx = tx; ly = ty; ev(BT_TOUCH, EV_ABS, ABS_MT_POSITION_X, (int)((float)tx * sc)); ev(BT_TOUCH, EV_ABS, ABS_MT_POSITION_Y, (int)((float)ty * sc)); ev(BT_TOUCH, EV_SYN, 0, 0); }
        moved = 0;
        if (held > 0 && now() - held > 2) { held = 0; if (!fork()) { execl("/system/bin/setprop", "setprop", "sys.powerctl", "shutdown", (char *)NULL); _exit(1); } }
        int dirty = 0;
        for (int i = 0; i < PL_N; i++) {
            uint32_t d = G[i].owner && kill((pid_t)G[i].owner, 0) && errno == ESRCH; if (d != dead[i]) { dead[i] = d; dirty = 1; }
            if (G[i].pushes != seen[i]) { seen[i] = G[i].pushes; dirty = 1; }
        }
        if (redraw) { redraw = 0; strip_draw(); for (int y = 0; y < sh; y++) memcpy(m + (uint32_t)y * fx.line_length + pw * 4, strip.p + y * st, (size_t)st * 4); if (!dirty) ioctl(fb, FBIOPAN_DISPLAY, &v); }
        if (!dirty) continue;
        memset(out, 0, sizeof out);
        for (int o = 0; o < PL_N; o++) {
            plane_t *g = &G[order[o]]; if (!g->owner || dead[order[o]] || !g->enabled) continue;
            uint32_t k = g->front, w = g->f[k].w, h = g->f[k].h, sd = g->f[k].stride, ga = g->glb ? g->alpha : 255; int X = g->x, Y = g->y, z = order[o]; const uint8_t *px = g->px[k];
            if (g->dpid) {
                uint32_t gen = g->dgen; if (dir[z].gen != gen) { if (dir[z].p) munmap(dir[z].p, dir[z].len); dir[z].p = 0; char pa[64]; snprintf(pa, sizeof pa, "/proc/%u/fd/%u", g->dpid, g->dfd); int q = open(pa, O_RDONLY | O_CLOEXEC); void *a = q < 0 ? MAP_FAILED : mmap(0, g->dlen, PROT_READ, MAP_SHARED, q, 0); if (q >= 0) close(q); if (a != MAP_FAILED) { dir[z].p = a; dir[z].len = g->dlen; } dir[z].gen = gen; }
                if (dir[z].p) px = dir[z].p;
            }
            if (!w || !ga || X < 0 || Y < 0) continue;
            for (uint32_t y = 0; y < h && y + (uint32_t)Y < H; y++) {
                uint32_t *d = out + (y + (uint32_t)Y) * W + X;
                if (g->f[k].fmt == 2) {
                    const uint8_t *l = px + y * sd, *c = px + g->f[k].uv + y / 2 * sd;
                    for (uint32_t x = 0; x < w && x + (uint32_t)X < W; x++) { int a = (l[x] - 16) * 298, u = c[x & ~1u] - 128, q = c[x | 1] - 128;
                        d[x] = (uint32_t)(cl((a + 409 * q + 128) >> 8) << 16 | cl((a - 100 * u - 208 * q + 128) >> 8) << 8 | cl((a + 516 * u + 128) >> 8)); }
                } else {
                    const uint32_t *s = (const uint32_t *)(const void *)(px + y * sd);
                    for (uint32_t x = 0; x < w && x + (uint32_t)X < W; x++) { uint32_t q = s[x], a = (q >> 24) * ga / 255; if (!a) continue; if (a == 255) { d[x] = q; continue; }
                        uint32_t r = 0; for (int b = 0; b < 24; b += 8) r |= (((q >> b & 255) * a + (d[x] >> b & 255) * (255 - a)) / 255) << b; d[x] = r; }
                }
            }
            g->shown = g->pushes;
        }
        uint32_t br = G[7].pad[0] ? G[7].pad[0] : 100; br = 25 + br * 75 / 100;       /* the menu's brightness: 10 % is still readable */
        if (br < 100) for (int i = 0; i < W * H; i++) { uint32_t q = out[i]; if (q) out[i] = ((q >> 16 & 255) * br / 100) << 16 | ((q >> 8 & 255) * br / 100) << 8 | (q & 255) * br / 100; }
        for (int y = 0; y < H; y++) if ((chg[y] = !fresh || memcmp(out + y * W, was + y * W, W * 4))) memcpy(was + y * W, out + y * W, W * 4);      /* only lines that changed go to the card */
        fresh = 1;
        if (own) { for (int y = 0; y < H; y++) if (chg[y]) memcpy(m + (uint32_t)y * fx.line_length, out + y * W, W * 4); }
        else for (int y = 0; y < sh; y++) {
            float q = ((float)y + .5f) * sc - .5f; if (q < 0) q = 0; int yi = (int)q; uint32_t yf = (uint32_t)((q - (float)yi) * 256); if (yi > H - 2) { yi = H - 2; yf = 256; } if (!chg[yi] && !chg[yi + 1]) continue;
            const uint32_t *a = out + yi * W, *b = a + W; uint32_t *d = (uint32_t *)(void *)(m + (uint32_t)y * fx.line_length);
            for (int x = 0; x < pw && x < sw; x++) {
                uint32_t i = (uint32_t)xi[x], t = (uint32_t)xf[x], a0 = a[i], a1 = a[i + 1], b0 = b[i], b1 = b[i + 1]; if (a0 == a1 && a0 == b0 && a0 == b1) { d[x] = a0; continue; }
#define MIX(p, q, t) ((((p) & 0xff00ff) * (256 - (t)) + ((q) & 0xff00ff) * (t)) >> 8 & 0xff00ff) | ((((p) & 0xff00) * (256 - (t)) + ((q) & 0xff00) * (t)) >> 8 & 0xff00)
                uint32_t u = MIX(a0, a1, t), w = MIX(b0, b1, t); d[x] = MIX(u, w, yf);
            }
        }
        ioctl(fb, FBIOPAN_DISPLAY, &v);
    }
}
