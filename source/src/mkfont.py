# makes font.h from DejaVu Sans (free licence): ASCII as 8-bit coverage, three sizes
import sys
from PIL import Image, ImageDraw, ImageFont
print('typedef struct { int h; const unsigned char *w; const int *o; const unsigned char *p; } font_t;')
for name, size in (('F32', 32), ('F25', 25), ('F17', 17)):
    H = size * 5 // 4; f = ImageFont.truetype(sys.argv[1], size); w = []; px = []
    for c in range(32, 127):
        n = max(1, int(f.getlength(chr(c)) + .5)); im = Image.new('L', (n, H)); ImageDraw.Draw(im).text((0, 0), chr(c), 255, font=f); w.append(n); px.append(im.tobytes())
    o = 0; off = []
    for p in px: off.append(o); o += len(p)
    j = lambda v: ','.join(map(str, v))
    print(f'static const unsigned char {name}w[]={{{j(w)}}};static const int {name}o[]={{{j(off)}}};static const unsigned char {name}p[]={{{j(b for p in px for b in p)}}};')
    print(f'__attribute__((unused)) static const font_t {name}={{{H},{name}w,{name}o,{name}p}};')
