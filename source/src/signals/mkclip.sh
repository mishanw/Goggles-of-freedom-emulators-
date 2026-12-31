#!/bin/sh
# Makes the video for a made-up Avatar signal out of any clip: only key pictures, 12 slices each, 1280 x 720. Every EVERYth picture, PICTURES of them.   mkclip.sh CLIP OUT.hevc QP PICTURES EVERY   SPDX: MIT
B=$(dirname "$0")
ffmpeg -v error -y -i "$1" -vf "select=not(mod(n\,$5)),hqdn3d=6:5:10:10,scale=-2:720,pad=1280:720:(ow-iw)/2:0:black,setpts=N/60/TB,drawtext=fontfile=/usr/share/fonts/truetype/dejavu/DejaVuSans-Bold.ttf:text='MADE-UP AVATAR SIGNAL':fontsize=30:fontcolor=white:x=(w-tw)/2:y=14:box=1:boxcolor=0x101418:boxborderw=8" -r 60 -frames:v $4 -an -map_metadata -1 -c:v libx265 -preset slow -x265-params "keyint=1:min-keyint=1:slices=12:ctu=64:qp=$3:log-level=error:wpp=1:repeat-headers=1:info=0:sao=0:no-sao=1" -pix_fmt yuv420p -f hevc "$2.tmp" && python3 -I "$B/likevtx.py" "$2.tmp" "$2"
rm -f "$2.tmp"
