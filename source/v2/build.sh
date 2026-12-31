#!/bin/sh
# Compiles the FPV Goggles V2 emulator's programs into v2/bin and WTFOS's own programs into v2/wtfos. Only needed after changing them. NDK=... WTFOS=folder with clones of wtfos-modloader (menu_hook/jni/inih filled in) and dinit; KDIR=kernel headers (arm64, 6.8.0-166)
set -e; cd "$(dirname "$0")"; B=$NDK/toolchains/llvm/prebuilt/linux-x86_64/bin; mkdir -p bin
C="$B/clang --target=armv7a-linux-androideabi23 -march=armv7-a -mfpu=neon-vfpv4 -O2 -std=gnu11 -Wall -Wno-unused-result -s"; L="-shared -fPIC -Wl,-soname"; S=../src
$C -o bin/g3init $S/g3init.c -ldl; $C -o bin/g3shell $S/g3shell.c; $C -o bin/g3adbd $S/adbd.c; $C -O3 -DW=1440 -DH=810 -o bin/g3panel $S/panel.c -lm
$C -o bin/v2small src/small.c; $C -O3 -o bin/v2radio src/radio.c -lm
$C $L,libduml_hal.so -fvisibility=hidden -o bin/libduml_hal.so src/hal.c; $C $L,libduml_osal.so -o bin/libduml_osal.so src/osal.c; $C $L,libmmscore.so -Wl,--allow-shlib-undefined -o bin/libmmscore.so src/mmscore.c; $C $L,libglassmenu.so -o bin/libglassmenu.so src/menulib.c
$C -rdynamic -o bin/dji_gls_wm150_original src/menu.c -Lbin -lglassmenu -lduml_hal -lz -lm
if [ -n "$WTFOS" ]; then M=$WTFOS/wtfos-modloader; mkdir -p wtfos/opt/bin wtfos/opt/lib wtfos/opt/sbin
    C="$C -ffile-prefix-map=$M=."; cp $M/modloader $M/modmanager wtfos/opt/bin/; $C -w -O3 $L,libmenu_hook.so -o wtfos/opt/lib/libmenu_hook.so -std=c99 $M/menu_hook/jni/menu_hook.c $M/menu_hook/jni/apps.c $M/menu_hook/jni/inih/ini.c -llog; $C -w $L,libmodloader_final.so -o wtfos/opt/lib/libmodloader_final.so $M/modloader_final/jni/modloader_final.c
    (cd $WTFOS/dinit && PATH=$B:$PATH make -s -C src clean all CXX="$B/armv7a-linux-androideabi23-clang++" CXXOPTS="-std=c++11 -Os -w -fno-rtti -fPIC" ) ; cp $WTFOS/dinit/src/dinit $WTFOS/dinit/src/dinitctl wtfos/opt/sbin/; $B/llvm-strip wtfos/opt/sbin/*; fi
python3 noflags.py bin/g3* bin/v2* bin/dji* bin/*.so wtfos/opt/lib/*.so wtfos/opt/sbin/*
if [ -n "$KDIR" ]; then T=$(mktemp -d); cp src/sdrring.c $T/sdrring.c; echo 'obj-m := sdrring.o' > $T/Makefile; make -s -C "$KDIR" M=$T ARCH=arm64 CROSS_COMPILE=aarch64-linux-gnu- modules; aarch64-linux-gnu-strip -g -o bin/sdrring-emulator.ko $T/sdrring.ko; rm -r $T; fi; ls -l bin wtfos/opt/*
