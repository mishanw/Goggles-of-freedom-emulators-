#!/bin/sh
# What fpvOS's start scripts do before the goggles' program (br-external/package/kestrel-native/run): the board's name, the card, the settings folder.
export PATH=/usr/local/bin:/bin:/sbin:/usr/bin HOME=/root
dt=/sys/firmware/devicetree/base; mkdir -p $dt /sys/devices/1000000.pwm /sys/class/pwm/pwmchip0/pwm0 /run/kestrel-gnd /mnt/app/state /mnt/sd
printf 'caddx,ascent-f401\0artosyn,ar9311\0' > $dt/compatible; printf 'Ascent goggles emulator' > $dt/model
ln -s /sys/devices/1000000.pwm /sys/class/pwm/pwmchip0/device; for f in export unexport pwm0/enable pwm0/period pwm0/duty_cycle; do : > /sys/class/pwm/pwmchip0/$f; done
mount --bind /mnt/extsd /mnt/sd; mkdir -p /mnt/sd/fpvos/recordings; ulimit -c 0
fly="--flight-script /mnt/app/made-up-flight.script"; grep -q hz.osd=off /proc/cmdline && fly=
while :; do
    # your own build of the program: put it on the card as kestrel-gnd
    p=/mnt/app/bin/kestrel-gnd; if [ -f /mnt/sd/kestrel-gnd ]; then cp /mnt/sd/kestrel-gnd /tmp/kestrel-gnd; ln -sf /mnt/app/bin/kestrel-hud /mnt/app/bin/kestrel-hud-vector /tmp/; chmod 755 /tmp/kestrel-gnd; p=/tmp/kestrel-gnd; echo "running the card's kestrel-gnd"; fi
    $p --assets /mnt/app/ui --control /run/kestrel-gnd/control --preferences /mnt/app/state/ui.conf --settings /mnt/app/state/receiver.conf --pairing /mnt/app/state/peer --recordings /mnt/sd/fpvos/recordings --no-radio $fly
    echo "kestrel-gnd ended: $?"; sleep 2
done
