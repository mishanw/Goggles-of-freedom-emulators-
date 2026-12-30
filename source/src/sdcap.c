/* Made-up antenna data at a real rate into OpenOFDM's real recorder (view/iq_rec.c, AGPL-3.0-or-later: queue in memory, 8 MiB pieces, straight to the card),
 * and beside it, if wanted, a steady video recording. argv: folder, MB/s of antenna data, seconds, queue MB, MB/s of video  (0: none), then for snapshots only:
 * length of one in seconds, one every so many seconds. SPDX: AGPL-3.0-or-later */
#include "iq_rec.c"
#include <sys/wait.h>
static double T(void) { return (double)iq_clock_us(CLOCK_MONOTONIC) * 1e-6; }
static void at(double t) { double w = t - T(); if (w > 0) usleep((useconds_t)(w * 1e6)); }
static int video(const char *dir, double mbs, double secs) {        /* a piece ten times a second, on the card once a second; how late does it get? */
    char p[300]; snprintf(p, sizeof p, "%s/VIDEO.MOV", dir); int fd = open(p, O_WRONLY | O_CREAT | O_TRUNC, 0644); if (fd < 0) return 1;
    const size_t n = (size_t)(mbs * 1e5); uint8_t *b = calloc(1, n); double t0 = T(), late = 0;
    for (int i = 0; i < (int)(secs * 10); i++) { at(t0 + i * .1); double due = t0 + i * .1; if (write(fd, b, n) != (ssize_t)n) { printf("video: %s\n", strerror(errno)); return 1; } if (i % 10 == 9) fdatasync(fd); double l = T() - due; if (l > late) late = l; }
    printf("VIDEO most behind %.0f ms\n", late * 1e3); fflush(stdout); return 0;
}
int main(int c, char **v) {
    if (c < 6) return 2; const double mbs = atof(v[2]), secs = atof(v[3]), vid = atof(v[5]), snap = c > 7 ? atof(v[6]) : 0, every = c > 7 ? atof(v[7]) : 0; mkdir(v[1], 0755); pid_t p = 0;
    if (vid > 0 && !(p = fork())) _exit(video(v[1], vid, secs));
    if (mbs <= 0) { waitpid(p, NULL, 0); return 0; }
    static uint8_t f[31744]; const uint32_t n = (sizeof f - 16) / 2; struct iqp_frame_hdr h = { .magic = IQP_MAGIC, .fmt = IQP_FMT_IQ88_30M, .n = (uint16_t)n }; for (size_t i = 16; i < sizeof f; i++) f[i] = (uint8_t)(i * 2654435761u >> 13);
    iq_rec_cfg_t k = { .dir = v[1], .any_disk = 1, .ram_mb = (uint32_t)atoi(v[4]), .rate_hz = (uint32_t)(mbs * 1e6 / 2), .ant_name = "made-up", .engine = "sdcap" };
    if (iq_rec_begin(&k)) return 1; iq_rec_stats_t s; do { usleep(1000); iq_rec_stats(&s); } while (s.state == IQ_REC_WAITING); if (s.state != IQ_REC_ON) { printf("not recording: %s\n", s.why); return 1; }
    const double t0 = T(); const uint64_t per = snap > 0 ? (uint64_t)(mbs * 1e6 * snap / sizeof f) : 0, want = per ? per * (uint64_t)(secs / every) : (uint64_t)(mbs * 1e6 * secs / sizeof f); double late = 0, first = -1; uint64_t bad = 0;
    for (uint64_t i = 0; i < want; i++) {
        const double due = t0 + (per ? (double)(i / per) * every + (double)(i % per) * sizeof f / (mbs * 1e6) : (double)i * sizeof f / (mbs * 1e6)); if ((i & 7) == 0) { at(due); double l = T() - due; if (l > late) late = l; }
        h.seq = (uint16_t)i; memcpy(f, &h, sizeof h); if (iq_rec_put(f, sizeof f, 0) < 0) { bad++; if (first < 0) first = T() - t0; }
    }
    const double made = T() - t0; iq_rec_end(); iq_rec_wait(60000); iq_rec_stats(&s); if (p) waitpid(p, NULL, 0);
    printf("RESULT sent=%.1f lost=%.1f first=%.2f queue=%.1f longest=%.0f source_late=%.0f took=%.2f why=%s\n", (double)want * sizeof f / 1e6, (double)bad * sizeof f / 1e6, first, (double)s.queued_max / 1048576., s.write_max_us / 1e3, late * 1e3, made, s.why);
    return 0;
}
