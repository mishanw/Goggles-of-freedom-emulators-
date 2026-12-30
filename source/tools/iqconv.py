"""Turns a recording from the TP-Link adapter (Open58: name.cs16 + name.json) into what the tests here can use.
  iqconv.py analog REC.cs16 OUT.iqp [seconds]   the Analog mod's own recording format (15.36 MS/s, one phase byte a sample): analog_view -r OUT.iqp
  iqconv.py side   REC.cs16 OUT.csv [step ms]   signal strength over time, busy share, centre and width, as tgbb-0.2 rows. No picture needed, works for any system
Needs numpy. The levels are relative (dBFS as the adapter gave them), not dBm."""
import json, struct, sys, uuid
import numpy as np
FS = 15.36e6
def meta(p):
    j = json.load(open(p[:-5] + '.json')); return j['sample_rate'], j.get('centre_hz', 0), j.get('shift_hz', 0)
def blocks(p, n, limit=None):
    a = np.memmap(p, '<i2', 'r'); a = a[:len(a) // 2 * 2].reshape(-1, 2); m = len(a) if limit is None else min(len(a), int(limit))
    for i in range(0, m, n): yield i, a[i:min(i + n, m)].astype(np.float32) @ np.array([1, 1j], np.complex64)
def analog(src, out, seconds=None):
    fs, centre, shift = meta(src); up, down = {40e6: (48, 125), 20e6: (96, 125), 10e6: (192, 125)}[fs]
    # overlapping blocks: transform, keep the channel with soft edges, transform back at 15.36 MS/s
    B = down * 2048; O = down * 128; M = up * 2048; hop = B - 2 * O; f = np.fft.fftfreq(B, 1 / fs); half = min(FS, fs) / 2
    g = np.clip((half - np.abs(f)) / (.1 * half), 0, 1).astype(np.float32); m2 = min(M, B) // 2
    idx = np.r_[np.arange(m2), np.arange(-m2, 0)]; N = 32032; left = np.empty(0, np.uint8); seq = 0; dc = None
    a = np.memmap(src, '<i2', 'r'); a = a[:len(a) // 2 * 2].reshape(-1, 2); a = a[:int(seconds * fs)] if seconds else a
    with open(out, 'wb') as fp:
        for i in range(0, len(a) - B, hop):
            x = a[max(0, i - O):i + B - O].astype(np.float32) @ np.array([1, 1j], np.complex64)
            m = x.mean(); dc = m if dc is None else dc * .9 + m * .1; x = x - dc              # the adapter's own offset, before the shift
            pk = int(min(32767, np.abs(x[::16]).max() / 16)); n = np.arange(max(0, i - O), i + B - O)
            x = x * np.exp(-2j * np.pi * np.mod(shift / fs * n, 1)).astype(np.complex64)
            if len(x) < B: x = np.concatenate([np.zeros(B - len(x), np.complex64), x])
            X = np.fft.fft(x) * g; Y = np.zeros(M, np.complex64); Y[idx] = X[idx]; y = np.fft.ifft(Y)[up * 128:-up * 128]
            p = np.concatenate([left, (np.rint(np.angle(y) * 128 / np.pi).astype(np.int64) & 255).astype(np.uint8)])
            while len(p) >= N: fp.write(struct.pack('<IHBBHHI', 0x31505149, seq & 65535, 1, 5, N, pk, 0) + p[:N].tobytes()); seq += 1; p = p[N:]
            left = p
    print(f'{seq * N / FS:.2f} s written to {out}')
def side(src, out, step=20):
    fs, centre, shift = meta(src); n = int(fs * step / 1000); win = 1024; w = np.hanning(win); rows = []; avg = np.zeros(win); lv = []
    for i, x in blocks(src, n):
        if len(x) < n: break
        x = x - x.mean(); p = (np.abs(x[:n // 64 * 64].reshape(-1, 64)) ** 2).mean(1) / 32768**2; lv.append(p)       # power every 64 samples (1.6 us at 40 MS/s)
        for s in range(0, n - win, max(win, n // 8)): avg += np.abs(np.fft.fftshift(np.fft.fft(x[s:s + win] * w))) ** 2
    p = np.stack(lv); d = lambda v: 10 * np.log10(np.maximum(v, 1e-12)); floor, top = np.percentile(p, 5), np.percentile(p, 95); thr = np.sqrt(floor * top); bursty = top > 4 * floor
    a = avg / avg.sum(); a = np.maximum(a - np.percentile(a, 15), 0); a[win // 2 - 1:win // 2 + 2] = 0; cs = np.cumsum(a) / max(a.sum(), 1e-12); lo, hi = np.searchsorted(cs, [.01, .99]); f = (np.array([lo, hi]) - win / 2) * fs / win
    o = open(out, 'w'); o.write('t_ms,kind,name,value,unit,status,source,age_ms\n'); T0 = 0
    for a_, b_ in (('schema', 'tgbb-0.2'), ('session', uuid.uuid4().hex[:12]), ('model', 'TP-Link adapter'), ('firmware', 'unknown'), ('recorder', 'iqconv-0.1'), ('time_base', 'recording_start')): o.write(f'{T0},meta,{a_},{b_},,ok,recorder,\n')
    o.write(f'0,event,start,recording,,ok,recorder,\n0,metric,air_centre,{(centre + f.mean()) / 1e6:.2f},MHz,ok,pc_adapter,0\n0,metric,air_width_99,{(f[1] - f[0]) / 1e6:.2f},MHz,ok,pc_adapter,0\n')
    for k, q in enumerate(p):
        t = int((k + 1) * step); on = q > thr; o.write(f'{t},metric,air_level,{d(q.mean()):.1f},dBFS,ok,pc_adapter,0\n')
        if bursty:
            o.write(f'{t},metric,air_busy,{on.mean() * 100:.0f},%,ok,pc_adapter,0\n'); o.write(f'{t},metric,air_bursts,{int((on[1:] & ~on[:-1]).sum())},count,ok,pc_adapter,0\n')
            if on.any(): o.write(f'{t},metric,air_burst_level,{d(q[on].mean()):.1f},dBFS,ok,pc_adapter,0\n')
    o.write(f'{int(len(p) * step)},event,stop,end of recording,,ok,recorder,\n'); o.close()
    print(f'{len(p)} steps of {step} ms, {(f[1] - f[0]) / 1e6:.1f} MHz wide around {(centre + f.mean()) / 1e6:.1f} MHz, floor {d(floor):.1f}, top {d(top):.1f} dBFS, {"comes in bursts" if bursty else "steady"}')
if __name__ == '__main__':
    a = sys.argv[1:]
    if len(a) < 3 or a[0] not in ('analog', 'side'): sys.exit(__doc__)
    (analog if a[0] == 'analog' else side)(a[1], a[2], *map(float, a[3:4]))
