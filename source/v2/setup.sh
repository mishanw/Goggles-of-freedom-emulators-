#!/bin/sh
# Makes the FPV Goggles V2 emulator's disks: called by ../setup.sh when MODEL says v2. No root needed. Downloads about 350 MB:
#   from Google:  the Android 6 armv7 system image (the 32-bit shell, tools and base libraries). Its terms: https://developer.android.com/studio/terms
#   from Ubuntu:  the arm64 kernel and its modules (GPL-2.0)
A=armeabi-v7a-23_r06.zip
get $A 93b1bf35cecc3dee3a8ff21982f231e725f4a957681b2023898715adc851a04e https://dl.google.com/android/repository/sys-img/android/$A
get $I a2555fb0fb40377bb0335f7acb283c74cfc5f2a3270747d3b5c7554ed02cd829 $U1/$I $U2/$I; get $M e5d6ee18f8bb4c84623c274c9c60b771704983e01865d7e58382a86b1f5d38f3 $U1/$M $U2/$M
echo "unpacking"; rm -rf tmp/root tmp/vendor tmp/k; mkdir -p tmp/k; ar p downloads/$I data.tar | tar -x -C tmp/k; ar p downloads/$M data.tar | tar -x -C tmp/k
[ -f tmp/armeabi-v7a/system.img ] || unzip -q -o downloads/$A armeabi-v7a/system.img armeabi-v7a/NOTICE.txt -d tmp
R=tmp/root; mkdir -p $R/system/bin $R/system/lib/modules $R/system/etc/g3 $R/system/gui $R/system/xbin $R/system/usr/share/zoneinfo $R/sbin; for d in dev proc sys tmp vendor data cache blackbox bin; do mkdir -p $R/$d; done
S=tmp/armeabi-v7a/system.img
for f in bin/linker bin/sh bin/grep usr/share/zoneinfo/tzdata bin/toybox bin/toolbox lib/libc.so lib/libdl.so lib/libm.so lib/libc++.so lib/liblog.so lib/libselinux.so lib/libcutils.so lib/libcrypto.so lib/libz.so lib/libpcre.so lib/libpackagelistparser.so lib/libbase.so lib/libstdc++.so; do debugfs -R "dump /$f $R/system/$f" $S 2>/dev/null; [ -s $R/system/$f ] || { rm -f $R/system/$f; case $f in lib/libpackage*) ;; *) echo "not found in Google's image: $f"; exit 1;; esac; }; done
for t in $(cat v2/etc-toybox); do ln -s toybox $R/system/bin/$t; done; for t in ps getevent dd df ioctl lsof top start stop log mount; do rm -f $R/system/bin/$t; ln -s toolbox $R/system/bin/$t; done
# the pidof in Google's Android 6 lists every program there is, so "kill $(pidof x)" would stop everything: use busybox's
rm -f $R/system/bin/pidof; printf '#!/system/bin/sh\nexec /opt/bin/busybox.real pidof "$@"\n' > $R/system/bin/pidof
cp bin/g3boot $R/sbin/; for f in g3init g3shell g3adbd g3panel v2radio dji_gls_wm150_original; do cp v2/bin/$f $R/system/bin/; done; cp v2/bin/*.so $R/system/lib/; ln -s dji_gls_wm150_original $R/system/bin/dji_glasses; ln -s /opt/bin/modloader $R/system/bin/dji_gls_wm150
cp v2/bin/v2small $R/system/bin/dji_mb_ctrl; cp v2/bin/v2small $R/system/bin/insmod; printf '#!/system/bin/sh\n# stand-in for the WTFOS package of this name; the emulator has no heat\nwhile sleep 1000; do :; done\n' > $R/system/bin/fan_control
chmod 755 $R/system/bin/* $R/sbin/* 2>/dev/null || true
: > $R/system/lib/modules/order; for m in virtio_dma_buf drm_shmem_helper virtio-gpu virtio_input; do f=$(find tmp/k/lib/modules -name "$m.ko.zst"); [ -n "$f" ] || continue; cp "$f" $R/system/lib/modules/; echo $m.ko.zst >> $R/system/lib/modules/order; done; cp v2/bin/sdrring-emulator.ko $R/system/lib/modules/
cp v2/init.rc $R/system/etc/g3/init.rc; cp v2/props $R/system/etc/g3/props; cp v2/props $R/system/build.prop; echo v2 > $R/system/etc/g3/model; echo '* u:object_r:default_prop:s0' > $R/property_contexts
printf 'export PATH=/sbin:/vendor/bin:/system/sbin:/system/bin:/system/xbin:/opt/bin:/opt/sbin\nexport HOME=/data\n' > $R/system/etc/mkshrc; ln -s /system/etc $R/etc; ln -s /blackbox/wtfos/opt $R/opt; ln -s /system/bin/sh $R/bin/sh
W=$R/system/etc/wtfos; cp -r v2/wtfos $W; mkdir -p $W/gui/xml $W/opt/etc/dinit.d/boot.d $W/opt/etc/preload.d/dji_gls_wm150 $W/opt/etc/preload.d/dji_glasses $W/opt/share/applications; cp v2/racing_top_menu.xml $W/gui/xml/; cp v2/racing_top_menu.xml $W/gui/xml/racing_top_menu.xml.orig
cp v2/bin/v2small $W/opt/bin/busybox; ln -s /opt/bin/busybox $R/system/xbin/busybox; chmod -R u+rwX,go+rX $W; chmod 755 $W/opt/bin/* $W/opt/sbin/*
W=tmp/vendor; mkdir -p $W/etc; echo 'emulator stand-in' > $W/etc/stand_in; (cd $W && find . -type f | sort | xargs sha256sum | sed 's|\./|/vendor/|') > $R/system/etc/g3/vendor.sha256
