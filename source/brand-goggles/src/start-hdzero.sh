#!/bin/sh
# What the goggles' own Linux does before the goggles' start script. The script itself (/mnt/app/script/rc.sh) is theirs, unchanged.
export PATH=/usr/local/bin:/bin:/sbin LD_LIBRARY_PATH=/usr/lib:/mnt/app/lib LD_PRELOAD=/usr/lib/shim.so
cd /mnt/app; ulimit -c 0
exec /bin/sh /mnt/app/script/rc.sh
