#!/bin/sh
set -eu
cd "$(dirname "$0")"
M=${1:-deps/fpvos}
set --
for f in ar8030_burst ar8030_dsp_rx ar8030_ldpc ar8030_osd ar8030_rx_wide ar8030_stream ar8030_tx fpvos_rx open8030_mac; do set -- "$@" "$M/service/$f.c"; done
for p in rx tx; do
 cc -O3 -DNDEBUG -D_GNU_SOURCE -I"$M/include" -o "ascent-$p" "../src/signals/ascent-$p.c" "$@" -lm -lpthread
done
