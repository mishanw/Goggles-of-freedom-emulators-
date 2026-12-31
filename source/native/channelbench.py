"""Synthetic cross-format and impairment checks. Requires NumPy, built iq-rx and kp_gen."""
from pathlib import Path
import statistics
import struct
import subprocess
import sys
import tempfile
import time
import numpy as np

sys.path.insert(0, str(Path(__file__).resolve().parent))
from iqbench import paced
from streambench import digest, h
from send_iq import iqp_frames

sys.path.insert(0, str(h.ROOT/'tools'))
import iqconv


def repack(src, dst, kind):
    # Use the same moving NTSC card in every format. Only the selected
    # antenna has video in the dual and quad antenna cases.
    phase = np.arange(256) * (2j*np.pi/256)
    z = np.exp(phase)
    pairs = np.stack((z.real, z.imag), axis=1)
    iq = np.rint(80*pairs).astype(np.int8)
    cells = np.floor(7*pairs).astype(np.int8).astype(np.uint8)
    nibbles = (cells[:,0]<<4) | (cells[:,1]&15)
    samples = 0
    with src.open('rb') as f, dst.open('wb') as out:
        for block, n, _ in iqp_frames(f):
            header = bytearray(block[:16])
            header[6] = kind
            p = np.frombuffer(block, np.uint8, offset=16)
            if kind == 2:
                data = nibbles[p].tobytes()
            elif kind == 3:
                data = bytes([1,5,1,0]) + np.stack((np.zeros_like(p),p),axis=1).tobytes()
            elif kind == 4:
                x = np.zeros((n,4,2),np.int8)
                x[:,3] = iq[p]
                data = x.tobytes()
            elif kind == 5:
                data = bytes(16) + iq[p].tobytes()
            else:
                data = p.tobytes()
            out.write(header + data)
            samples += n
    return samples/15_360_000


def decode(mode, path, options=''):
    start = time.monotonic()
    with path.open('rb') as f, subprocess.Popen([h.DROID/'iq-rx',mode,*options.split()],
            stdin=f, stdout=subprocess.PIPE) as proc:
        result = []
        for w,height,frame in h.rgb_frames(proc.stdout):
            if mode == 'iqp' and len(result) < 15:
                assert (w,height)==(720,484)
                row = frame[435*w*3:436*w*3:3]
                edge = next(x for x,v in enumerate(row) if v>195)
                assert abs(edge - (10+(2+len(result)//2)*19.9)) < 5, edge
            result.append(digest(frame))
        assert proc.wait() == 0
    return result, time.monotonic()-start


def bench(folder):
    for mode, name in [('analog','analog'), ('hdzero','hd')]:
        base = folder/name
        options = ['--frames','30'] if mode == 'analog' else ['--hdz','--snr','28','--seconds','1']
        subprocess.run([h.DROID/'kp_gen',base,'--mhz','5770','--centre','5770',*options],check=True)
        path = base.with_suffix('.cs16')
        clean, _ = decode(mode,path)
        for settings in ('gain=75 noise=1 seed=7','mute=40 period=250'):
            ref, elapsed = decode(mode,path,settings)
            assert ref and ref != clean and ref == decode(mode,path,settings)[0]
            sent, frames = paced(mode,path,settings)
            print(mode,settings,'clean',len(clean),'impaired',len(ref),'speed',round(1/elapsed,2))
            assert [x for _,x in frames] == ref

    original = folder/'card.iqp'
    iqconv.analog(str(folder/'analog.cs16'),str(original))
    for kind, name in enumerate(('PHASE8','IQ44','PH8X2','IQ8X4','IQ8_MRC4'),1):
        path = folder/'test.iqp'
        duration = repack(original,path,kind)
        options = {3:'antenna=1',4:'antenna=3'}.get(kind,'')
        ref,elapsed = decode('iqp',path,options)
        assert len(ref) == 55
        sent,frames = paced('iqp',path,options,duration)
        assert [x for _,x in frames] == ref
        # IQP generator uses 8192 samples per packet, first decoded field is 4.
        delays = [1000*(t-sent[int((i+4)*1001/60000*15_360_000/8192)])
                  for i,(t,_) in enumerate(frames) if i>=10]
        print(name,'offline x',round(duration/elapsed,2),'median/p95 ms',
              round(statistics.median(delays),2), round(statistics.quantiles(delays,n=20,method='inclusive')[18],2))


if __name__ == '__main__':
    with tempfile.TemporaryDirectory() as tmp:
        bench(Path(tmp))
