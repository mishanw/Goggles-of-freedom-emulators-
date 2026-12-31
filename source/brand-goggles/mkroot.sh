#!/bin/sh
# sh mkroot.sh goggle|boxpro|goggle2|ascent : out/MODEL/base.cpio (the pretend goggles' small system) and app.img (the goggles' /mnt/app)
set -e; cd "$(dirname "$0")"; M=$1; R=$(mktemp -d); W=$HOME/w; O=out/$M; mkdir -p $O; umask 022
mkdir -p $R/bin $R/sbin $R/etc $R/lib/modules $R/usr/lib $R/usr/local/bin
cp out/hz $R/init; ln -s ../../../init $R/usr/local/bin/hz; for t in dispw aww insmod fw_setenv; do ln -s ../../../init $R/usr/local/bin/$t; done
cp $W/debs/arm64/usr/bin/busybox $R/bin/busybox 2>/dev/null || cp $W/debs/arm64/bin/busybox $R/bin/busybox; chmod 755 $R/bin/busybox $R/init
for t in $(qemu-aarch64-static $R/bin/busybox --list); do [ $t = insmod ] || [ $t = busybox ] || ln -s busybox $R/bin/$t; done
echo $M > $R/etc/model; echo 'root:x:0:0:root:/root:/bin/sh' > $R/etc/passwd; echo 'root:x:0:' > $R/etc/group
if [ $M = ascent ]; then cp src/start-ascent.sh $R/etc/start.sh; else
cp $W/debs/armhf/lib/arm-linux-musleabihf/libc.so $R/lib/libc.so; ln -s libc.so $R/lib/ld-musl-armhf.so.1; cp -L $W/rt/libgcc_s.so.1 $W/rt/libgcc_s-*.so.1 $W/rt/libstdc++.so.6 $R/usr/lib/ 2>/dev/null || true
printf '/usr/lib:/lib\n' > $R/etc/ld-musl-armhf.path
cp out/lib/*.so $R/usr/lib/; cp src/start-hdzero.sh $R/etc/start.sh; chmod 755 $R/usr/lib/*.so $R/lib/libc.so; fi
python3 cpio.py $R $O/base.cpio
A=$(mktemp -d); if [ $M = ascent ]; then N=250; cp -r $W/asc/runtime/. $A/; cp $W/asc/kg/tools/test/data/made-up-flight.script $A/; mkdir -p $A/state; chmod -R a+rX,u+w $A; else N=96; H=$W/hdzero-goggle/mkapp/app; case $M in goggle) P=HDZGOGGLE; V=GOGGLE;; boxpro) P=HDZBOXPRO; V=BOXPRO;; goggle2) P=HDZGOGGLE2; V=GOGGLE2;; esac
for d in app language resource script setting.ini; do cp -r $H/$d $A/; done; echo $P > $A/platform; cp $W/hdzero-goggle/VERSION $A/version; arm-linux-gnueabihf-strip -o $A/app/HDZGOGGLE $W/arm-$V/HDZGOGGLE; chmod -R a+rX,u+w $A; chmod 755 $A/app/HDZGOGGLE $A/script/*.sh; mkdir -p $A/log; fi
rm -f $O/app.img; truncate -s ${N}M $O/app.img; mke2fs -q -F -t ext4 -O ^metadata_csum -E root_owner=0:0 -L app -d $A $O/app.img; rm -rf $R $A; cat $O/base.cpio out/mod.cpio > $O/start.cpio; ls -la $O
