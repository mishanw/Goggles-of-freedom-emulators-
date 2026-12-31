"""Paced 40 MS/s CS16 to live disk benchmark. Run with python3 -I native/iqbench.py."""
import pathlib
import socket
import statistics
import subprocess
import sys
import tempfile
import threading
import time

sys.path.insert(0, str(pathlib.Path(__file__).resolve().parent))
from streambench import clock, digest, h, live, reader

from send_iq import BLOCK, RATE, send, send_iqp


# Mode, raster, output count after acquisition and first field/frame index
# for the pinned five-second generator fixtures.
CASES = {
    'hdzero': ('hdzero', (960, 720), 299, 0),
    'hdzero-narrow': ('hdzero-narrow', (720, 536), 299, 0),
    'analog': ('analog', (720, 484), 296, 4),
    'pal': ('analog', (720, 576), 247, 3),
}


def fixture(kind, path):
    if kind in ('analog', 'pal'):
        options = ['--frames', '125', '--pal'] if kind == 'pal' else ['--frames', '150']
    else:
        options = ['--hdz', '--snr', '28', '--seconds', '5']
        if kind == 'hdzero-narrow':
            options.extend(['--hdz-mode', '540p60'])
    subprocess.run([h.DROID/'kp_gen', path, '--mhz', '5770', '--centre', '5770', *options], check=True)


def source_time(kind, index):
    # kp_gen NTSC locks after two whole frames. Each subsequent field is a picture.
    # 720p60 has 426 OFDM symbols, with an extra symbol every seventh frame.
    index += CASES[kind][3]
    if kind == 'analog':
        return index * 1001 / 60000
    if kind == 'pal':
        return index / 50
    if kind == 'hdzero-narrow':
        return (index * 268 + index // 3) * 1056 / 17e6
    return (index * 426 + index // 7) * 1056 / 27e6


def reference(kind, path):
    stamps = []
    start = clock()
    with path.open('rb') as f, subprocess.Popen([h.DROID/'iq-rx', CASES[kind][0]], stdin=f,
                                               stdout=subprocess.PIPE) as proc:
        for w, height, data in h.rgb_frames(proc.stdout):
            assert (w, height) == CASES[kind][1]
            if len(stamps) < 32:
                # Check the moving test card independently of its fingerprint.
                y = int(height * (.9 if kind in ('analog', 'pal') else .82))
                row = data[y*w*3:(y+1)*w*3:3]
                edge = next(x for x,v in enumerate(row) if v > 195)
                expected = 16*len(stamps)
                if kind in ('analog', 'pal'):
                    step = 3.98 if kind == 'analog' else 4.72
                    expected = (14.5 if kind == 'pal' else 10) + (len(stamps) + CASES[kind][3])//2 * step
                assert abs(edge - expected) <= 2, (kind, edge, expected)
            stamps.append(digest(data))
        assert proc.wait() == 0
    assert len(stamps) == CASES[kind][2]
    print(kind, 'offline including fingerprints', round(path.stat().st_size/RATE/(clock()-start),2), 'x')
    return stamps


def paced(kind, path, options="", duration=None):
    frames, sent = [], []
    done = threading.Event()
    emu = type('Guest', (), {})()
    source = live.Live(emu)
    consumer = threading.Thread(target=reader, args=(emu.live, frames, done))
    consumer.start()
    try:
        with socket.socket() as probe:
            probe.bind(('127.0.0.1', 0))
            addr = probe.getsockname()
        source.start(f'iq {kind} {addr[1]} {options}')
        for _ in range(100):
            try:
                client = socket.create_connection(addr, timeout=5)
                break
            except ConnectionRefusedError:
                time.sleep(.02)
        else:
            raise RuntimeError('No IQ listener')
        with client, path.open('rb') as f:
            elapsed = (send_iqp if kind == "iqp" else send)(client, f, sent)
        time.sleep(.2)
    finally:
        done.set()
        consumer.join(2)
        source.close()
    assert frames, "No decoded frames"
    print('sent in', round(elapsed,3), 's, received', len(frames), 'first ms', round((frames[0][0]-sent[0])*1000,1))
    assert elapsed < 1.03*(duration or path.stat().st_size/RATE), "sender fell behind"
    return sent, frames


def bench(kind, path):
    ref = reference(kind, path)
    sent, frames = paced(CASES[kind][0], path)
    cursor, delays = 0, []
    for t, fingerprint in frames:
        # HDZero bars repeat periodically. Match in order, including any skipped frames.
        i = ref.index(fingerprint, cursor)
        cursor = i+1
        if i >= 10:
            delays.append(1000*(t-sent[int(source_time(kind, i)*RATE/BLOCK)]))
    print(kind, 'steady', len(delays), '/',len(ref)-10, 'median/p95 ms',
          round(statistics.median(delays),2),round(statistics.quantiles(delays,n=20,method='inclusive')[18],2))
    assert len(delays) >= .95*(len(ref)-10)


if __name__ == '__main__':
    for mode in CASES:
        with tempfile.TemporaryDirectory() as temp:
            base = pathlib.Path(temp)/mode
            fixture(mode, base)
            bench(mode, base.with_suffix('.cs16'))
