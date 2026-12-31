/* Drawing for the emulator's own menu and button strip: text, round boxes, circles, convex shapes; soft edges. */
#include "font.h"
#include <math.h>
#include <stdint.h>
typedef struct { uint32_t *p; int w, h; } cv_t;
static inline void g_px(cv_t *c, int x, int y, uint32_t col, float cov) {
    if (x < 0 || y < 0 || x >= c->w || y >= c->h || cov <= 0) return; if (cov > 1) cov = 1;
    uint32_t *d = &c->p[y * c->w + x], o = *d, r = 0; unsigned a = (unsigned)((float)(col >> 24) * cov), oa = o >> 24;
    if (a >= 255) { *d = col; return; }
    unsigned na = a + oa * (255 - a) / 255; if (!na) return;
    for (int b = 0; b < 24; b += 8) r |= (((col >> b & 255) * a + (o >> b & 255) * (oa * (255 - a) / 255)) / na & 255) << b;
    *d = na << 24 | r;
}
static inline void g_box(cv_t *c, int x, int y, int w, int h, float r, uint32_t col) {
    int q = (int)r + 1;
    for (int j = 0; j < h; j++) for (int i = 0; i < w; i++) {
        if (i == q && j >= 0 && w > 2 * q + 4) {                /* the straight part of a line: no edges to work out */
            int a = x + q < 0 ? 0 : x + q, b = x + w - q > c->w ? c->w : x + w - q; int in = y + j >= 0 && y + j < c->h && (col >> 24 == 255 || a >= b || !(c->p[(y + j) * c->w + a] >> 24));
            if (in) { uint32_t *d = c->p + (y + j) * c->w, seen = a < b ? d[a] : 0; for (int k = a; k < b; k++) if (col >> 24 == 255 || d[k] == seen) d[k] = col; else g_px(c, k, y + j, col, 1); i = w - q; }
        }
        float dx = r - (i < w / 2 ? i + .5f : w - i - .5f), dy = r - (j < h / 2 ? j + .5f : h - j - .5f);
        g_px(c, x + i, y + j, col, dx > 0 && dy > 0 ? r - sqrtf(dx * dx + dy * dy) + .5f : 1);
    }
}
static inline void g_disc(cv_t *c, float x, float y, float r, uint32_t col) {
    for (int j = (int)(y - r) - 1; j <= (int)(y + r) + 1; j++) for (int i = (int)(x - r) - 1; i <= (int)(x + r) + 1; i++) { float a = i + .5f - x, b = j + .5f - y; g_px(c, i, j, col, r - sqrtf(a * a + b * b) + .5f); }
}
/* corners clockwise on the screen */
static inline void g_poly(cv_t *c, const float *v, int n, uint32_t col) {
    float x0 = 1e9f, y0 = 1e9f, x1 = -1e9f, y1 = -1e9f;
    for (int i = 0; i < n; i++) { x0 = fminf(x0, v[2 * i]); x1 = fmaxf(x1, v[2 * i]); y0 = fminf(y0, v[2 * i + 1]); y1 = fmaxf(y1, v[2 * i + 1]); }
    for (int j = (int)y0 - 1; j <= (int)y1 + 1; j++) for (int i = (int)x0 - 1; i <= (int)x1 + 1; i++) {
        float m = 1;
        for (int k = 0; k < n; k++) { const float *a = v + 2 * k, *b = v + 2 * ((k + 1) % n); float ex = b[0] - a[0], ey = b[1] - a[1]; m = fminf(m, (ex * (j + .5f - a[1]) - ey * (i + .5f - a[0])) / sqrtf(ex * ex + ey * ey) + .5f); }
        g_px(c, i, j, col, m);
    }
}
static inline int g_width(const font_t *f, const char *s) { int n = 0; for (; *s; s++) { int k = (unsigned char)*s - 32; if (k < 0 || k > 94) k = '?' - 32; n += f->w[k]; } return n; }
static inline int g_text(cv_t *c, const font_t *f, int x, int y, const char *s, uint32_t col) {
    for (; *s; s++) {
        int k = (unsigned char)*s - 32; if (k < 0 || k > 94) k = '?' - 32;
        for (int j = 0; j < f->h; j++) for (int i = 0; i < f->w[k]; i++) { unsigned a = f->p[f->o[k] + j * f->w[k] + i]; if (a) g_px(c, x + i, y + j, col, (float)a / 255); }
        x += f->w[k];
    }
    return x;
}
static inline void g_mid(cv_t *c, const font_t *f, int x, int y, const char *s, uint32_t col) { g_text(c, f, x - g_width(f, s) / 2, y, s, col); }
/* a triangle pointing 0 up, 1 right, 2 down, 3 left */
static inline void g_arrow(cv_t *c, float x, float y, float r, int dir, uint32_t col) {
    static const float D[4][6] = { { 0, -1, 1, .7f, -1, .7f }, { 1, 0, -.7f, 1, -.7f, -1 }, { 0, 1, -1, -.7f, 1, -.7f }, { -1, 0, .7f, -1, .7f, 1 } };
    float v[6]; for (int i = 0; i < 6; i++) v[i] = (i & 1 ? y : x) + D[dir][i] * r; g_poly(c, v, 3, col);
}
