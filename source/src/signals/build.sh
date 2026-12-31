#!/bin/sh
# Compiles the programs for live = hdzero, avatar and ascent into signals/ (they come ready). Needs aarch64-linux-gnu-gcc and g++, cmake, git.   sh src/signals/build.sh WORK-FOLDER
#   signal-hdzero   Auburn/fpvDROID's kp_gen, unchanged (GPL-2.0): makes a made-up HDZero signal
#   openipc-tx      a made-up OpenIPC air unit for the mod Falcon, with its falcon-link (GPL-2.0-only)
#   ascent-tx, -rx  a made-up fpvOS air unit, and the fpvOS mod's own receiver fed from a pipe (AGPL-3.0-or-later)
set -e; W=$1; H=$(cd "$(dirname "$0")" && pwd); B=$H/../../signals; mkdir -p "$W" "$B"
get() { [ -d "$W/$1" ] || git clone -q "https://github.com/$2" "$W/$1"; git -C "$W/$1" checkout -q "$3"; }
get droid Auburn/fpvDROID 61d856a; get fpvos bkleiner/tinkerglass-mod-fpvos ${FPVOS:-d21180d}
cmake -S "$W/droid/native/dsp" -B "$W/kp" -DCMAKE_SYSTEM_NAME=Linux -DCMAKE_SYSTEM_PROCESSOR=aarch64 -DCMAKE_C_COMPILER=aarch64-linux-gnu-gcc -DCMAKE_CXX_COMPILER=aarch64-linux-gnu-g++ -DCMAKE_EXE_LINKER_FLAGS="-static -s" -DCMAKE_BUILD_TYPE=Release >/dev/null
make -C "$W/kp" kp_gen >/dev/null; cp "$W/kp/kp_gen" "$B/signal-hdzero"
M=$W/fpvos; S=; for f in ar8030_burst ar8030_dsp_rx ar8030_ldpc ar8030_osd ar8030_rx_wide ar8030_stream ar8030_tx fpvos_rx open8030_mac; do S="$S $M/service/$f.c"; done
for p in tx rx; do aarch64-linux-gnu-gcc -O2 -w -static -s -mcpu=cortex-a55 -D_GNU_SOURCE -I"$M/include" -o "$B/ascent-$p" "$H/ascent-$p.c" $S -lm -lpthread; done
L=$H/falcon-link      # from github.com/djedenn/Tinkerglass-Mod-Falcon at 6511e51, unchanged
aarch64-linux-gnu-gcc -O3 -ffast-math -w -static -s -mcpu=cortex-a55 -D_GNU_SOURCE -I"$L/include" -o "$B/openipc-tx" "$H/openipc-tx.c" "$L"/src/*.c -lm; ls -l "$B"
