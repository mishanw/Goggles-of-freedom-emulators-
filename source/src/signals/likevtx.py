"""Makes x265's all-key-picture H.265 look like the Avatar VTX's: likevtx.py IN.hevc OUT.hevc   SPDX: MIT"""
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
