"""Run with python3 -I tests/display_modes.py. Needs FFmpeg and loopback."""
from pathlib import Path
import socket
import subprocess
import sys
import tempfile
import time

sys.path.insert(0, str(Path(__file__).resolve().parents[1]))
import hostdecode
import live


def cadence(path, mode, expected, raster):
    source = live.Live(type('Guest', (), {})())
    times = []
    try:
        source.start(f'{mode} "{path}"')
        deadline = time.monotonic() + 8
        while time.monotonic() < deadline:
            source._next()
            if source.now[0] != 1:
                continue
            assert source.now[1:5] == (*raster, 1920, 1080)
            times.append(time.monotonic())
            if len(times) > expected and times[-1] - times[expected] >= 2:
                break
    finally:
        source.close()
    assert len(times) > expected*2
    rate = (len(times)-expected-1)/(times[-1]-times[expected])
    print(mode, round(rate, 2))
    assert abs(rate-expected) < 2


def aspect(data, option, expected):
    with socket.socket() as probe:
        probe.bind(('127.0.0.1', 0))
        addr = probe.getsockname()
    source = live.Live(type('Guest', (), {})())
    try:
        source.start(f'iq analog {addr[1]} {option}')
        for _ in range(100):
            try:
                client = socket.create_connection(addr, timeout=5)
                break
            except ConnectionRefusedError:
                time.sleep(.02)
        else:
            raise RuntimeError('No IQ listener')
        with client:
            client.sendall(data)
            deadline = time.monotonic()+3
            while time.monotonic() < deadline:
                source._next()
                if source.now[0] == 1:
                    assert source.now[1:5] == (720, 484, *expected)
                    return
            raise AssertionError(source.status())
    finally:
        source.close()


with tempfile.TemporaryDirectory() as d:
    path = Path(d)/'test card.mov'
    subprocess.run(['ffmpeg','-v','error','-f','lavfi','-i','testsrc2=size=320x180:rate=60000/1001',
                    '-t','1','-c:v','mpeg4',path], check=True)
    cadence(path, 'file', 30, (1280, 720))
    cadence(path, 'file-rate', 60, (960, 540))
    if (hostdecode.DROID/'iq-rx').is_file():
        subprocess.run([hostdecode.DROID/'kp_gen', Path(d)/'card', '--frames','6','--mhz','5770','--centre','5770'], check=True)
        data = (Path(d)/'card.cs16').read_bytes()
        for opt, size in [('',(1440,1080)), ('4:3',(1440,1080)), ('16:9',(1920,1080)), ('inset',(1280,960))]:
            aspect(data, opt, size)
        print('Analog layouts passed')
    else:
        print('Analog skipped. Build iq-rx and kp_gen to exercise the receiver.')
