#!/bin/sh
# gcc for the goggles' own C library (musl), 32-bit ARM
S=$HOME/w/debs/armhf
G=$(arm-linux-gnueabihf-gcc -print-file-name=include)
link=1; sh=0; for a in "$@"; do case $a in -c|-E|-S|-M|-MM) link=0;; -shared) sh=1;; esac; done
P=arm-linux-gnueabihf
if [ $link = 0 ]; then exec $P-gcc -nostdinc -isystem $S/usr/include/arm-linux-musleabihf -isystem $G -isystem $HOME/w/kh "$@"; fi
L=$S/usr/lib/arm-linux-musleabihf; GL=$(dirname $(arm-linux-gnueabihf-gcc -print-libgcc-file-name))
if [ $sh = 1 ]; then exec $P-gcc -nostdinc -isystem $S/usr/include/arm-linux-musleabihf -isystem $G -isystem $HOME/w/kh -nostdlib -shared "$@" -L$S/lib/arm-linux-musleabihf -L$L -lc -lgcc; fi
exec $P-gcc -nostdinc -isystem $S/usr/include/arm-linux-musleabihf -isystem $G -isystem $HOME/w/kh -nostdlib -no-pie -Wl,-dynamic-linker,/lib/ld-musl-armhf.so.1 $L/crt1.o $L/crti.o "$@" -L$S/lib/arm-linux-musleabihf -L$L -lc -lgcc -lgcc_eh $L/crtn.o
