/* Shows pictures that the computer outside sends, live, on the video layer: the stand-in for DJI's live view. The picture was received and
 * decoded OUTSIDE (Open58, a capture device, a window); nothing in here decodes a radio signal. They come through a pretend disk, "LIVE" (live.py):
 * its first 4096 bytes are the next message, and reading them waits until there is one: "G3LV", kind, w, h, width and height on the screen, length,
 * number, then short data. Longer data lies at 1 MiB. Reading the next message says that this one is done, so the sender always sends its newest picture.
 *   kind 0  nothing new         kind 1  a picture, 3 bytes a dot, red first         kind 2  no picture any more         kind 3  what is shown, as text
 *   kind 4  a piece of a raw recording, for a mod's own decoder: written to the pipe LIVE_IQ, done once it is taken   SPDX: MIT */
#define _GNU_SOURCE
#include "planes.h"
#include <errno.h>
#include <fcntl.h>
#include <signal.h>
#include <stddef.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/file.h>
#include <sys/mman.h>
#include <sys/stat.h>
#include <unistd.h>
#define V 4
#define NOTE "/dev/g3/live"                                /* what is shown, for the menu: there while a picture is */
#define LIVE_IQ "/tmp/live.iqp"
#define DATA (1 << 20)
typedef struct { uint32_t magic, kind, w, h, dw, dh, len, num; } msg_t;
_Static_assert(offsetof(plane_t, px) % 4096 == 0 && sizeof(plane_t) % 4096 == 0, "the disk writes straight into the picture");
static int disk = -1, have, lock_ = -1; static plane_t *g; static char note[200] = "Live picture from the computer";
static int find(void) {
    char p[64], n[32];
    for (int i = 0; i < 26; i++) { snprintf(p, sizeof p, "/sys/block/vd%c/serial", 'a' + i); int f = open(p, O_RDONLY | O_CLOEXEC); if (f < 0) continue; ssize_t k = read(f, n, sizeof n - 1); close(f); if (k < 4 || strncmp(n, "LIVE", 4)) continue; snprintf(p, sizeof p, "/dev/vd%c", 'a' + i); return open(p, O_RDONLY | O_DIRECT | O_CLOEXEC); }
    return -1;
}
static int get(void *to, size_t n) { size_t k = 0; n = (n + 4095) & ~4095ul; while (k < n) { ssize_t r = pread(disk, (uint8_t *)to + k, n - k, (off_t)(DATA + k)); if (r > 0) k += (size_t)r; else return -1; } return 0; }
static void give_up(void) { if (!have) return; g->enabled = 0; g->owner = 0; g->pushes++; flock(lock_, LOCK_UN); have = 0; }
/* The layer is free for others whenever DJI's own live view would be off it: a mod hides the menu for its own picture, or DJI's program is stopped */
static int menu_runs(void) {                                 /* by its own layer, 2 or 5: Tinkerglass starts it as its child, so the service's state doesn't tell */
    for (int i = 2; i <= 5; i += 3) { char p[40], n[16] = ""; const uint32_t o = g[i - V].owner; if (!o) continue; snprintf(p, sizeof p, "/proc/%u/comm", o); int f = open(p, O_RDONLY | O_CLOEXEC); if (f < 0) continue; ssize_t k = read(f, n, sizeof n - 1); close(f); if (k >= 11 && !strncmp(n, "dji_glasses", 11)) return 1; }
    return 0;
}
static int wanted(void) { return access("/data/tinkerglass/run/display/gui_hide", F_OK) && menu_runs(); }
static void tell(int on) { if (!on) { unlink(NOTE); return; } int f = open(NOTE ".new", O_WRONLY | O_CREAT | O_TRUNC | O_CLOEXEC, 0644); if (f >= 0) { (void)!write(f, note, strlen(note)); close(f); rename(NOTE ".new", NOTE); } }
static void show(const msg_t *m) {
    if (!wanted()) { give_up(); return; }
    if (!have) { if (flock(lock_, LOCK_EX | LOCK_NB)) return; have = 1; }
    const uint32_t k = !g->front; if (get(g->px[k], m->len)) return;
    g->f[k].fmt = 3; g->f[k].w = m->w; g->f[k].h = m->h; g->f[k].stride = m->w * 3; g->dw = m->dw; g->dh = m->dh; g->x = (1920 - (int)m->dw) / 2; g->y = (1080 - (int)m->dh) / 2; g->glb = 1; g->alpha = 255; g->dpid = 0; g->owner = (uint32_t)getpid(); g->enabled = 1;
    __sync_synchronize(); g->front = k; g->pushes++;
    for (int i = 0; i < 100 && g->shown != g->pushes; i++) usleep(2000);      /* until the panel has drawn it: no picture is sent for nothing */
}
/* a piece for the mod's decoder; what it doesn't take within 20 s is dropped */
static int iq = -1;
static uint8_t d[(1 << 20) + 4096] __attribute__((aligned(4096)));
static void feed(size_t n) {
    if (n > 1 << 20 || get(d, n)) return;
    if (iq < 0) { mkfifo(LIVE_IQ, 0666); iq = open(LIVE_IQ, O_RDWR | O_NONBLOCK | O_CLOEXEC); if (iq >= 0) fcntl(iq, F_SETPIPE_SZ, 1 << 20); }      /* open both ways: the decoder never sees an end */
    size_t k = 0; int idle = 0; while (iq >= 0 && k < n && idle < 200) { ssize_t r = write(iq, d + k, n - k > 65536 ? 65536 : n - k); if (r > 0) { k += (size_t)r; idle = 0; } else { usleep(100000); idle++; } }
}
int main(void) {
    signal(SIGPIPE, SIG_IGN); int p; while ((p = open(PL_PATH, O_RDWR | O_CLOEXEC)) < 0) usleep(100000);
    if ((disk = find()) < 0) return 0;                       /* an emulator started without live pictures */
    g = (plane_t *)mmap(0, sizeof(plane_t) * PL_N, PROT_READ | PROT_WRITE, MAP_SHARED, p, 0) + V; lock_ = open("/dev/g3/plane4.lock", O_RDWR | O_CREAT | O_CLOEXEC, 0666); unlink(NOTE);
    static uint8_t h[4096] __attribute__((aligned(4096))); int on = 0;
    for (;;) {
        if (have && !wanted()) give_up();
        if (pread(disk, h, sizeof h, 0) != sizeof h) { on = 0; give_up(); tell(0); usleep(500000); continue; }
        msg_t m; memcpy(&m, h, sizeof m); if (m.magic != 0x564c3347) { usleep(500000); continue; }
        if (m.kind == 1 && m.w >= 2 && m.h >= 2 && m.w <= 1920 && m.h <= 1080 && m.dw >= 2 && m.dh >= 2 && m.dw <= 1920 && m.dh <= 1080 && m.len == m.w * m.h * 3) { if (!on) { on = 1; tell(1); } show(&m); }
        else if (m.kind == 2) { on = 0; give_up(); tell(0); }
        else if (m.kind == 3) { h[4095] = 0; snprintf(note, sizeof note, "%s", (char *)h + sizeof m); if (on) tell(1); }
        else if (m.kind == 4) { if (!on) { on = 1; tell(1); } feed(m.len); }
    }
}
