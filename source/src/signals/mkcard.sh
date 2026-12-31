#!/bin/sh
# Makes a made-up test card as H.265: only key pictures, 12 slices each, 60 a second, and an empty message after every picture (as the Avatar VTX ends its pictures).   mkcard.sh NAME OUT.hevc QP PICTURES   SPDX: MIT
B=$(dirname "$0"); N=$4
ffmpeg -v error -y -f lavfi -i "color=c=0x202830:s=1280x720:r=60" -f lavfi -i "color=c=white:s=80x80:r=60" -filter_complex "[0]drawbox=0:96:183:320:0xc0c0c0:fill,drawbox=183:96:183:320:0xc0c000:fill,drawbox=366:96:183:320:0x00c0c0:fill,drawbox=549:96:183:320:0x00c000:fill,drawbox=732:96:183:320:0xc000c0:fill,drawbox=915:96:183:320:0xc00000:fill,drawbox=1098:96:182:320:0x0000c0:fill,drawtext=fontfile=/usr/share/fonts/truetype/dejavu/DejaVuSans-Bold.ttf:text='$1 TEST SIGNAL (made up)':fontsize=52:fontcolor=white:x=40:y=445[b];[b][1]overlay=x='mod(n,$N)*1200/$N':y=520[v]" -map "[v]" -frames:v $N -c:v libx265 -x265-params "keyint=1:min-keyint=1:slices=12:ctu=64:qp=$3:log-level=error:wpp=1:repeat-headers=1:info=0:sao=0:no-sao=1" -pix_fmt yuv420p -f hevc $2.tmp && python3 -I - $2.tmp $2 <<'P'
import re,sys
# The VTX's streams allow dependent slices, and Kookaburra reads the headers so; x265 can't write that. So: the flag into the PPS, and its bit (0) into every slice but the first.
un=lambda b: re.sub(b'\0\0\3',b'\0\0',b)
def esc(b):
    o=bytearray(); z=0
    for c in b:
        if z>=2 and c<4: o.append(3); z=0
        o.append(c); z=0 if c else z+1
    return bytes(o)
pack=lambda t: int(t.ljust(-(-len(t)//8)*8,'0'),2).to_bytes(-(-len(t)//8),'big')
def ue(t,i): z=t.index('1',i)-i; return i+2*z+1
def dep(n):
    r=un(n[2:])
    if n[0]>>1==34: t=''.join(f'{x:08b}' for x in r); assert t[:3]=='110'; return n[:2]+esc(pack((t[:2]+'1'+t[3:]).rstrip('0')))
    if n[0]>>1>31 or r[0]>>7: return n
    t=''.join(f'{x:08b}' for x in r[:12]); i=11; assert t[2]=='1' and t[i:i+3]=='011'; i=ue(t,i); i=ue(t,i); assert t[i:i+2]=='11'; end=-(-(i+2)//8)      # type I, QP, no entry points, the 1 before the data
    return n[:2]+esc(pack(t[:3]+'0'+t[3:i+2])+r[end:])
b=open(sys.argv[1],'rb').read(); at=[m.start() for m in re.finditer(b'\0\0\1',b)]+[len(b)]; o=b''; sei=b'\0\0\0\1\x50\1\5\x10'+b'emulator-testing'+b'\x80'; k=0
for a,e in zip(at,at[1:]):
    n=dep(b[a+3:e].rstrip(b'\0')); t=n[0]>>1
    if t==32 and o: o+=sei
    o+=b'\0\0\0\1'+n; k+=t<32
open(sys.argv[2],'wb').write(o+sei); print(k,'slices',len(o)//1024,'KB')
P
rm -f $2.tmp
