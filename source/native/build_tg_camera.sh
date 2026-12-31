#!/bin/sh
# Compile the standalone renderer in a separate checkout. SPDX-License-Identifier: MIT
set -eu
latest=no
if [ "${1:-}" = "--latest" ]; then
    latest=yes
    shift
fi
if [ "$#" != 2 ]; then
    echo 'Usage: sh native/build_tg_camera.sh [--latest] /path/to/tgemu /path/to/new-camera' >&2
    exit 2
fi
root=$1
out=$2
if [ -e "$out" ] || [ -L "$out" ]; then
    echo "Output already exists: $out" >&2
    exit 1
fi
tmp=$(mktemp -d)
trap 'rm -f "$tmp/clock.h" "$tmp/camera.c"; rmdir "$tmp"' EXIT
camera=$root/camera/camera.c
if [ "$latest" = yes ]; then
    # Skip overdue raw captures before requesting the pose or drawing any pixels.
    # Keep the original 50 Hz time grid, rolling shutter and JPEG link model.
    awk '
        /const double when = .*next .*1e-6;/ {
            n++
            print "        /* G2/G3 raw preview: skip whole missed camera periods. */"
            print "        if (raw) {"
            print "            const int64_t period = 1000000 / FPS;"
            print "            const int64_t lag = now_us() - next;"
            print "            if (lag >= period) next += (lag / period) * period;"
            print "        }"
        }
        {print}
        END {if (n != 1) exit 1}
    ' "$camera" >"$tmp/camera.c" || { echo "Unsupported camera.c version" >&2; exit 1; }
    camera=$tmp/camera.c
fi
set -- -O3 -ffast-math -fno-finite-math-only -I"$root" -I"$root/third_party/stb" \
    "$camera" "$root/camera/world.c" "$root/camera/geo.c" -o "$out"
case $(uname -s) in
    Darwin)
        omp=$(brew --prefix libomp)
        cat >"$tmp/clock.h" <<'HEADER'
#include <time.h>
#ifndef TIMER_ABSTIME
#define TIMER_ABSTIME 1
/* camera/video.h sleeps until an absolute monotonic deadline. */
static int clock_nanosleep(int clock, int flags, const struct timespec *target, void *unused) {
    struct timespec now;
    clock_gettime(CLOCK_MONOTONIC, &now);
    long long ns = (target->tv_sec - now.tv_sec)*1000000000LL + target->tv_nsec - now.tv_nsec;
    if (ns <= 0) return 0;
    struct timespec delay = { ns / 1000000000, ns % 1000000000 };
    return nanosleep(&delay, NULL);
}
#endif
HEADER
        cc -include "$tmp/clock.h" -Xpreprocessor -fopenmp "$@" -L"$omp/lib" -lomp
        ;;
    Linux) cc -fopenmp "$@" -pthread -lm ;;
    *) echo 'Use macOS or Linux' >&2; exit 1 ;;
esac
