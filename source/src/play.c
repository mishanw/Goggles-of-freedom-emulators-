/* Plays a goggles recording as the stand-in for DJI's live picture, on the video layer, at its real pace. It gives the layer up while
 * Tinkerglass hides DJI's menu for another picture, as DJI's own does when its radio is taken. argv: file made by tools/replay.py */
#include "planes.h"
#include <fcntl.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/file.h>
#include <sys/mman.h>
#include <time.h>
#include <unistd.h>
#define V 4
static double now(void) { struct timespec t; clock_gettime(CLOCK_MONOTONIC, &t); return (double)t.tv_sec + (double)t.tv_nsec / 1e9; }
int main(int c, char **v) {
    FILE *f = c > 1 ? fopen(v[1], "rb") : NULL; if (!f) return 0;                  /* nothing to replay */
    uint32_t h[5]; if (fread(h, 4, 5, f) != 5 || h[0] != 0x31593347 || !h[1] || h[1] > 1920 || !h[2] || h[2] > 1080 || !h[3]) return 1;   /* "G3Y1", w, h, milliseconds a frame, first frame's time */
    const uint32_t w = h[1], hh = h[2], n = w * hh * 3 / 2; int p = -1; while ((p = open(PL_PATH, O_RDWR | O_CLOEXEC)) < 0) usleep(100000);
    plane_t *g = (plane_t *)mmap(0, sizeof(plane_t) * PL_N, PROT_READ | PROT_WRITE, MAP_SHARED, p, 0) + V; int l = open("/dev/g3/plane4.lock", O_RDWR | O_CREAT | O_CLOEXEC, 0666), have = 0;
    const double t0 = now() + h[4] / 1e3; static uint8_t b[1920 * 1080 * 3 / 2]; long shown = 0;
    for (long k = 0; fread(b, 1, n, f) == n; k++) {
        const double due = t0 + (double)k * h[3] / 1e3, late = now() - due; if (late < 0) usleep((useconds_t)(-late * 1e6)); else if (late > h[3] / 1e3) continue;
        int hidden = !access("/data/tinkerglass/run/display/gui_hide", F_OK);
        if (hidden && have) { g->enabled = 0; g->owner = 0; g->pushes++; flock(l, LOCK_UN); have = 0; }
        if (!hidden && !have && !flock(l, LOCK_EX | LOCK_NB)) { g->owner = (uint32_t)getpid(); g->glb = 1; g->alpha = 255; g->x = (int)(1920 - w) / 2 & ~1; g->y = (int)(1080 - hh) / 2 & ~1; g->enabled = 1; have = 1; }
        if (!have) continue;
        uint32_t i = !g->front; memcpy(g->px[i], b, n); g->f[i].fmt = 2; g->f[i].w = w; g->f[i].h = hh; g->f[i].stride = w; g->f[i].uv = w * hh; __sync_synchronize(); g->front = i; g->pushes++; shown++;
    }
    if (have) { g->enabled = 0; g->owner = 0; g->pushes++; }
    printf("replay: %ld pictures shown\n", shown); return 0;
}
