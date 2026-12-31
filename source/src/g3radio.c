/* Pretend radio parts for mods that receive the Walksnail Avatar signal with the goggles' own radio. Nothing is sent or received: a made-up signal is played from a file.
 *   ip, iwnpi                              say yes to everything: there is no Wi-Fi chip
 *   g3radio rx MHZ GAIN PIPE SECS STOP     in the place of Kookaburra's kooka-rx: silence until the signal is made, then the signal, as fast as the mod's decoder keeps up here
 *   g3radio calls LINK ID                  in the place of the part of kooka-core that calls the VTX through the Wi-Fi chip
 * The idea of a program in the place of kooka-rx is from Kookaburra's own test (test/live/vtx.py, github.com/lyrebird-fpv/kookaburra-fpv); no code of it is in here.   SPDX: MIT */
#define _GNU_SOURCE
#include <fcntl.h>
#include <signal.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <sys/wait.h>
#include <time.h>
#include <unistd.h>
#define DIR_ "/data/local/tmp/g3-signal"
static volatile int stop; static void end(int s) { (void)s; stop = 1; }
static double now(void) { struct timespec t; clock_gettime(CLOCK_MONOTONIC, &t); return (double)t.tv_sec + (double)t.tv_nsec / 1e9; }
static void word(const char *p, const char *w) { if (!p) return; char q[300]; snprintf(q, sizeof q, "%s.new", p); FILE *f = fopen(q, "w"); if (f) { fprintf(f, "%s\n", w); fclose(f); rename(q, p); } }
static int there(const char *p) { return p && !access(p, F_OK); }
/* The newest line of the mod's own log: how many bursts it could not do in time, and how much processor was left */
static int heard(const char *log, long *at, int *late, int *idle, int *ok) {
    FILE *f = fopen(log, "r"); if (!f) return 0; char l[1024]; int got = 0; fseek(f, *at, SEEK_SET);
    while (fgets(l, sizeof l, f) && strchr(l, '\n')) { *at = ftell(f); char *a = strstr(l, " bursts late"), *b = strstr(l, "processor idle "), *c = strstr(l, "blocks "); if (strncmp(l, "live ", 5) || !a || !b || !c) continue; while (a > l && a[-1] != ' ') a--; *late = atoi(a); *idle = atoi(b + 15); *ok = atoi(c + 7); got = 1; }
    fclose(f); return got;
}
static int rx(int c, char **v) {
    if (c > 2 && !strcmp(v[2], "stock")) { puts("radio: back to normal"); return 0; }
    if (c < 7) return 2;
    const char *stopf = v[6], *d = getenv("KOOKA_DIR"), *sig = getenv("G3_SIGNAL"); char mine[200], core[200], log[200], flag[200], sp[64]; if (!d) d = "/data/local/tmp"; snprintf(mine, sizeof mine, DIR_ "/avatar-tree.iqp"); if (!sig) sig = there("/tmp/inbox/avatar.iqp") ? "/tmp/inbox/avatar.iqp" : mine;      /* your own: avatar.iqp in the folder files */
    snprintf(core, sizeof core, "%s/kooka-core.real", d); snprintf(log, sizeof log, "%s/kooka-live.log", d); snprintf(flag, sizeof flag, "%s/g3-playing", d); unlink(flag);
    signal(SIGPIPE, SIG_IGN); int o = open(v[4], O_WRONLY | O_CLOEXEC); if (o < 0) { puts("failed: no pipe"); return 1; }
    puts("kooka-rx: receiving (emulator: a pretend radio with a made-up signal)"); fflush(stdout);
    static uint8_t b[16 + 65536 * 2]; const double t0 = now(), secs = atof(v[5]); pid_t mk = 0; int r = 0;
    if (!there(sig)) { mkdir(DIR_, 0755); mk = fork(); if (!mk) { execl("/system/bin/sh", "sh", "/system/etc/g3/radio/make-avatar.sh", core, DIR_, (char *)NULL); _exit(127); } }
    uint8_t q[16 + 1536] = { 0x49, 0x51, 0x50, 0x31, 0, 0, 9, 0, 0, 4, 1, 0 };       /* 1024 samples of nothing */
    unsigned seq = 0; while (!stop && !there(stopf)) {
        if (mk) { int s; if (waitpid(mk, &s, WNOHANG) == mk) { mk = 0; printf("signal: %s after %.0f s\n", s ? "could not be made" : "made", now() - t0); fflush(stdout); if (s) { r = 1; puts("failed: the made-up signal could not be made"); goto out; } } }
        if (!mk && there(sig)) break;
        q[4] = (uint8_t)seq; q[5] = (uint8_t)(seq++ >> 8 & 0x3f); if (write(o, q, sizeof q) < 0) goto out; usleep(100000);
    }
    int f = open(sig, O_RDONLY | O_CLOEXEC); if (f < 0) goto out;
    word(flag, "1"); double slow = getenv("G3_SLOW") ? atof(getenv("G3_SLOW")) : 60, due = now(), told = now(); long at = 0; const int fixed = !!getenv("G3_SLOW"); { FILE *l = fopen(log, "r"); if (l) { fseek(l, 0, SEEK_END); at = ftell(l); fclose(l); } }
    snprintf(sp, sizeof sp, "signal: plays, %.0f times slower than real\n", slow); fputs(sp, stdout); fflush(stdout);
    while (!stop && now() - t0 < secs * 1000) {
        ssize_t k = read(f, b, 16); if (k != 16) { if (lseek(f, 0, SEEK_SET)) break; if (read(f, b, 16) != 16) break; }
        const unsigned n = b[8] | b[9] << 8, lost = b[12] | b[13] << 8 | (unsigned)b[14] << 16, len = (n + 1) / 2 * 3; if (b[0] != 0x49 || (b[6] & 15) != 9 || read(f, b + 16, len) != (ssize_t)len) break;
        b[4] = (uint8_t)seq; b[5] = (uint8_t)(seq++ >> 8 & 0x3f); b[6] &= 0x7f; for (size_t i = 0; i < 16 + len;) { ssize_t w = write(o, b + i, 16 + len - i); if (w <= 0) goto out; i += (size_t)w; }
        due += (n + lost) / 27e6 * slow; double w = due - now(); if (w < -2) due = now(); if (w > 0) usleep((useconds_t)(w * 1e6)); if (there(stopf)) break;
        int late = 0, idle = 0, ok = 0; if (!fixed && now() - told > 2 && heard(log, &at, &late, &idle, &ok)) { told = now(); const double was = slow; if (late) slow *= 1.25; else if (idle > 15 && ok > 90) slow *= idle > 40 ? .8 : .93; if (slow < 1) slow = 1; if (slow > 400) slow = 400; if (slow != was) { printf("signal: %.0f times slower than real\n", slow); fflush(stdout); } }
    }
out: if (mk > 0) kill(mk, SIGTERM); unlink(flag); close(o); puts("radio: back to normal"); return r;
}
static int calls(void) {
    const char *d = getenv("KOOKA_DIR"), *st = getenv("KOOKA_STATE"); char flag[200], x[200]; if (!d) d = "/data/local/tmp"; snprintf(flag, sizeof flag, "%s/g3-playing", d); snprintf(x, sizeof x, "%s/kooka-stop", d);
    puts("0 ms: calling (emulator: a pretend VTX, nothing is sent)\n0 ms: state: looking for the VTX"); fflush(stdout); word(st, "look");
    while (!stop && !there(x) && !there(flag)) usleep(200000);
    if (!stop && !there(x)) { puts("1 ms: state: connected"); fflush(stdout); word(st, "play"); }      /* not "on": then the mod says "lost" when there is no picture for 1.5 s, which is normal at this speed */
    while (!stop && !there(x)) usleep(200000);
    puts("all calls done"); return 0;
}
int main(int c, char **v) {
    const char *me = strrchr(v[0], '/'); me = me ? me + 1 : v[0]; signal(SIGTERM, end); signal(SIGINT, end);
    if (!strcmp(me, "ip")) return 0;
    if (!strcmp(me, "iwnpi")) { puts(c > 2 && !strcmp(v[2], "get_channel") ? "ret: status 0 : primary_channel:161,center_channel:159 :end" : "ret: status 0 :end"); return 0; }
    if (c > 1 && !strcmp(v[1], "rx")) return rx(c, v);
    if (c > 1 && !strcmp(v[1], "calls")) return calls();
    fputs("usage: g3radio rx|calls ...\n", stderr); return 2;
}
