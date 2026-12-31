"""Run with python3 -I tests/receiver.py. Requires ffmpeg."""
import pathlib
import socket
import subprocess
import sys
import time

sys.path.insert(0, str(pathlib.Path(__file__).resolve().parents[1]))
import live

with socket.socket(socket.AF_INET, socket.SOCK_DGRAM) as sock:
    sock.bind(('127.0.0.1', 0))
    port = sock.getsockname()[1]

source = live.Live(type('Guest', (), {})())
try:
    source.start(f'receiver {port}')
    time.sleep(.35)
    with subprocess.Popen(['ffmpeg', '-loglevel', 'error', '-re', '-f', 'lavfi',
                           '-i', 'testsrc2=size=320x240:rate=30', '-t', '3',
                           '-c:v', 'mpeg2video', '-f', 'mpegts',
                           f'udp://127.0.0.1:{port}?pkt_size=1316']) as sender:
        frames = 0
        deadline = time.monotonic() + 5
        while frames < 10 and time.monotonic() < deadline:
            source._next()
            if source.now[0] == 1:
                assert source.now[1:5] == (960, 540, 1920, 1080)
                assert len(source.now[5]) == 960 * 540 * 3
                frames += 1
        assert frames == 10, frames
        sender.terminate()
finally:
    source.close()
assert source.child is None
print('Receiver passed')
