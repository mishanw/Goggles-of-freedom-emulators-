/* Plays a recording over and over into a pipe: the stand-in for a radio that keeps sending. The program behind it sets the speed, or the file RATE (bytes a second), which
 * may change while it plays. Every 4 s the file SPEED says how many bytes a second went through.   pace FILE PIPE SPEED [RATE]   SPDX: MIT */
#define _GNU_SOURCE
#include <fcntl.h>
#include <stdio.h>
#include <stdlib.h>
#include <sys/stat.h>
#include <time.h>
#include <unistd.h>
static double now(void) { struct timespec t; clock_gettime(CLOCK_MONOTONIC, &t); return (double)t.tv_sec + (double)t.tv_nsec / 1e9; }
static double number(const char *p) { char b[32] = ""; int f = open(p, O_RDONLY | O_CLOEXEC); if (f < 0) return 0; (void)!read(f, b, sizeof b - 1); close(f); return atof(b); }
int main(int c, char **v) {
    if (c < 4) return 2;
    static char b[65536]; int f = open(v[1], O_RDONLY | O_CLOEXEC), o = open(v[2], O_WRONLY | O_CLOEXEC); if (f < 0 || o < 0) return 1;
    double due = now(), t0 = due, sent = 0; int any = 0;
    for (;;) {
        ssize_t n = read(f, b, sizeof b); if (n < 0) return 1; if (!n) { if (!any || lseek(f, 0, SEEK_SET)) return 1; continue; }
        any = 1; for (ssize_t k = 0; k < n;) { ssize_t r = write(o, b + k, (size_t)(n - k)); if (r <= 0) return 0; k += r; }
        double t = now(); sent += (double)n; if (t - t0 > 4) { char q[80]; snprintf(q, sizeof q, "%s.new", v[3]); FILE *s = fopen(q, "w"); if (s) { fprintf(s, "%.0f\n", sent / (t - t0)); fclose(s); rename(q, v[3]); } t0 = t; sent = 0; }
        double rate = c > 4 ? number(v[4]) : 0; if (rate > 0) { due += (double)n / rate; if (due < t) due = t; else usleep((useconds_t)((due - t) * 1e6)); }
    }
}
