/* The fpvOS mod's own receiver (service/fpvos_rx.c) fed from a file or a pipe instead of the radio chip: 1 ms pieces as the radio hands them over (.fiq).
 * ascent-rx IN.fiq OUT.hevc. The same recording may come again and again: then it starts afresh.   SPDX-License-Identifier: AGPL-3.0-or-later */
#include "fpvos_rx.h"
#include <stdlib.h>
#include <string.h>
#include <time.h>
static int framed, n, keys; static void au(const uint8_t *d, size_t len, int key, void *c) { uint32_t size = len; if (framed) fwrite(&size, sizeof size, 1, c); fwrite(d, 1, len, c); fflush(c); n++; keys += key; }
static int seen; static void burst(const fpvos_rx_burst_info *i, void *c) { (void)c; if (seen++ < 12) fprintf(stderr, "burst mcs %d packets %d pilots %.2f locked %d\n", i->mcs, i->mac_pkts, i->pcoh, i->rhythm_locked); }
int main(int c, char **v) {
    framed = c == 4 && !strcmp(v[3], "--framed");
    if (c < 3) return 2; FILE *f = !strcmp(v[1], "-") ? stdin : fopen(v[1], "rb"), *o = !strcmp(v[2], "-") ? stdout : fopen(v[2], "wb"); if (!f || !o) return 1; setvbuf(o, 0, _IOFBF, 1 << 20); setvbuf(stderr, 0, _IOLBF, 1024); fpvos_rx_config k = { 0 }; k.on_au = au; k.cb_ctx = o; k.on_burst = burst; k.workers = 3; fpvos_rx *r = fpvos_rx_create(&k);
    uint8_t *s = malloc(S2_FIQ_SLOT_BYTES); struct timespec a, b; clock_gettime(CLOCK_MONOTONIC, &a); int m = 0; uint32_t was = 0; while (fread(s, 1, S2_FIQ_SLOT_BYTES, f) == S2_FIQ_SLOT_BYTES) { uint32_t q; memcpy(&q, s, 4); if (q < was) { fpvos_rx_flush(r); fpvos_rx_destroy(r); r = fpvos_rx_create(&k); m = 0; } was = q; fpvos_rx_push_slot_at(r, s, (int64_t)m * 1000000); m++; }
    fpvos_rx_flush(r); clock_gettime(CLOCK_MONOTONIC, &b); fpvos_rx_stats t; fpvos_rx_get_stats(r, &t); fclose(o);
    fprintf(stderr, "%d ms of signal in %.1f s: %llu bursts, %llu locked, %llu packets, %llu video bytes, %d pictures (%d key)\n", m, (double)(b.tv_sec - a.tv_sec) + (b.tv_nsec - a.tv_nsec) / 1e9, (unsigned long long)t.bursts_detected, (unsigned long long)t.bursts_locked, (unsigned long long)t.mac_pkts, (unsigned long long)t.video_bytes, n, keys);
    for (int i = 0; i < FPVOS_RATE_STATS; i++) if (t.coded_blocks[i]) fprintf(stderr, "rate %d: %llu blocks, %llu damaged\n", i, (unsigned long long)t.coded_blocks[i], (unsigned long long)t.coded_bad[i]); return n == 0; }
