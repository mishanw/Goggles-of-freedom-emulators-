#!/bin/sh
set -eu
cd "$(dirname "$0")"
cc -O3 picture.c -o picture $(pkg-config --cflags --libs libavcodec libswscale libavutil)
