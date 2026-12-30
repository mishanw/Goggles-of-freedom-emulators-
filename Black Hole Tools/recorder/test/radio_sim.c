/* Plays the part of a mod that has the radio: hands made-up or recorded readings to the recorder through black_hole_client.h, at their real pace.
 *   radio_sim PLAN [loop seconds]     lines: S ms selection gain v0 v1 v2 v3    and    L ms selection file.iqp ("gone": wrong memory, for the test)
 * SPDX-License-Identifier: AGPL-3.0-or-later */
#ifndef _GNU_SOURCE
#define _GNU_SOURCE
#endif
#include "black_hole_client.h"
#include <fcntl.h>
#include <stdio.h>
#include <stdlib.h>
#include <sys/stat.h>
#include <sys/wait.h>
static double T(void) { struct timespec t; clock_gettime(CLOCK_MONOTONIC, &t); return t.tv_sec * 1e3 + t.tv_nsec / 1e6; }
static int play(const char *plan, char kind, double loop) {
    bh_client c = BH_CLIENT("radio_sim"); FILE *f = fopen(plan, "r"); char l[600]; if (!f) return 1;
    double t0 = T(), base = t0, end = t0 + loop, last = 0, longest = 0, late = 0; long n = 0, no = 0, unwanted = 0;
    for (;;) {
        if (!fgets(l, sizeof l, f)) { if (loop <= 0 || T() > end) break; rewind(f); base += last + (kind == 'S' ? 50 : 500); continue; }
        if (loop > 0 && T() > end) break;
        double at; int sel, k = 0; if (l[0] != kind || sscanf(l + 1, "%lf %d%n", &at, &sel, &k) < 2) continue;
        last = at; double w = base + at - T(); if (w > 0) usleep((useconds_t)(w * 1e3)); else if (-w > late) late = -w;
        int r; double a;
        if (kind == 'S') {
            int g; float v[4]; char s[4][20]; if (sscanf(l + 1 + k, "%d %19s %19s %19s %19s", &g, s[0], s[1], s[2], s[3]) != 5) continue;
            for (int i = 0; i < 4; i++) v[i] = strtof(s[i], NULL);
            a = T(); r = bh_send_strength(&c, sel, g, v);
        } else {
            char p[500]; struct stat st; if (sscanf(l + 1 + k, "%499s", p) != 1) continue;
            if (!bh_wants_looks()) { unwanted++; continue; }
            int fd = open(p, O_RDONLY); if (fd < 0 || fstat(fd, &st)) return 1;
            int64_t t = bh_now_ms(); char *m = bh_look_begin(&c, (uint32_t)st.st_size); if (!m) { no++; close(fd); continue; }
            for (off_t o = 0; o < st.st_size; ) { ssize_t q = pread(fd, m + o, (size_t)(st.st_size - o), o); if (q <= 0) return 1; o += q; }
            close(fd); a = T(); r = bh_look_send(&c, sel, 40, 5732000000ull, 15360000u, t);
        }
        double d = T() - a; if (d > longest) longest = d; n++; no += r < 0;
    }
    printf("%c sent=%ld refused=%ld unwanted=%ld longest_call_ms=%.2f late_ms=%.0f seconds=%.1f\n", kind, n - no, no, unwanted, longest, late, (T() - t0) / 1e3); fflush(stdout); return 0;
}
int main(int c, char **v) {
    if (c < 2) return 2;
    const double loop = c > 2 ? atof(v[2]) * 1e3 : 0; pid_t p = fork(); if (!p) _exit(play(v[1], 'L', loop));
    int r = play(v[1], 'S', loop), s; waitpid(p, &s, 0); return r || s;
}
