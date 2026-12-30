/* Shared by entry.c and recorder.c. SPDX-License-Identifier: AGPL-3.0-or-later */
#ifndef BLACK_HOLE_H
#define BLACK_HOLE_H

/* What has the radio, one byte each, sent by entry.c to the recorder's stdin. The end of that stream means: stop. */
enum { BH_DJI = 'd', BH_ANALOG = 'a', BH_OPENOFDM = 'o', BH_FPVOS = 'f',
       BH_LOOKS_ON = 'L', BH_LOOKS_OFF = 'l' };       /* the setting for looks */

static inline const char *bh_mod_name(int c) {
    return c == BH_ANALOG ? "analog" : c == BH_OPENOFDM ? "open_ofdm" : c == BH_FPVOS ? "fpvos" : c == BH_DJI ? "dji" : 0;
}

/* The settings: record is the option's text. An unknown text counts as Off. */
static inline int bh_wanted(const char *record, int with_dji, int with_analog, int now) {
    if (record[0] == 'W') return 1;                         /* With everything */
    if (record[0] != 'O' || record[1] != 'n') return 0;     /* Off */
    return now == BH_DJI ? with_dji : now == BH_ANALOG ? with_analog : 0;
}
#endif
