"""Makes a synthetic analog (NTSC, FM) recording in the Analog mod's own format: test picture, exact timing, optional noise.
usage: mkrec.py out.iqp [frames] [noise, radians]
With a name ending in .iq it is written for the pretend radio, on 5732 MHz (channel R3): live radio out.iq"""
import sys, struct, numpy as np
from PIL import Image, ImageDraw, ImageFont
FS, SC = 15.36e6, 3579545.4545
out = sys.argv[1]; frames = int(sys.argv[2]) if len(sys.argv) > 2 else 8; noise = float(sys.argv[3]) if len(sys.argv) > 3 else .05
PER = 512512                                   # samples in one frame at 15.36 MS/s, exactly
def picture(k):
    im = Image.new('RGB', (720, 484), (40, 40, 40)); d = ImageDraw.Draw(im)
    for i, c in enumerate([(190,190,190),(190,190,0),(0,190,190),(0,190,0),(190,0,190),(190,0,0),(0,0,190)]): d.rectangle([i*103, 0, i*103+103, 300], fill=c)
    f = lambda s: ImageFont.load_default(size=s)
    d.rectangle([90, 170, 630, 250], fill=(0,0,0)); d.text((110, 178), 'MADE-UP ANALOG SIGNAL', fill=(255,255,255), font=f(42))
    d.rectangle([k*720//frames, 330, k*720//frames+60, 390], fill=(255,255,255)); d.text((40, 415), 'no real transmitter: made by mkrec.py', fill=(230,230,230), font=f(28))
    return np.asarray(im, float) / 255
n = np.arange(PER); half = 2*n*525/PER; hl = half.astype(int); x = (half-hl)*(1e6/(2*15734.2657)); j = hl % 1050; fj = j % 525; start = j % 2 == 0
lx = np.where(start, x, x + 1e6/(2*15734.2657))
eq = (fj < 6) | ((fj >= 12) & (fj < 18)); broad = (fj >= 6) & (fj < 12); normal = fj >= 18
sync = (eq & (x < 2.3)) | (broad & (x < 27.1)) | (normal & start & (x < 4.7))
act = normal & (fj >= 42) & (lx > 10.0) & (lx < 62.5); burst = normal & (lx > 5.3) & (lx < 7.8)
fs = np.where(start, fj, fj-1); row = np.clip(((fs-42)//2)*2 + (j >= 525), 0, 483); col = np.clip(((lx-10.0)/52.5*720).astype(int), 0, 719)
phase = 0.; seq = 0; rng = np.random.default_rng(1); N = PER//16
with open(out, 'wb') as fp:
    if out.endswith('.iq'): fp.write(struct.pack('<IHHIIBBBBi', 0x31514946, 1, 64, int(FS), 5732, 4, 1, 1, 0, 0).ljust(64, b'\0'))
    for k in range(frames):
        p = picture(k)[row, col]; y = p @ [.299,.587,.114]; u = .492*(p[:,2]-y); v = .877*(p[:,0]-y)
        w = 2*np.pi*SC*(n + k*PER)/FS
        s = np.where(sync, -.45, 0) + np.where(act, .08 + 1.0*y + 1.0*(u*np.sin(w) + v*np.cos(w)), 0) - np.where(burst, .2*np.sin(w), 0)
        a = phase + np.cumsum(s - .65); phase = a[-1] % (2*np.pi)
        if out.endswith('.iq'):
            q = 28 * np.exp(1j * (a + noise * rng.standard_normal(PER))); fp.write(np.rint(np.stack([q.real, q.imag], 1)).astype(np.int8).tobytes()); continue
        b = (np.rint((a + noise*rng.standard_normal(PER))*256/(2*np.pi)).astype(np.int64) & 255).astype(np.uint8)
        for i in range(0, PER, N): fp.write(struct.pack('<IHBBHHI', 0x31505149, seq & 65535, 1, 5, N, 8000, 0) + b[i:i+N].tobytes()); seq += 1
print(out, frames, 'frames')
