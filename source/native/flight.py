"""Loopback flight instruments, timed CSV replay and local comparisons. SPDX-License-Identifier: MIT"""
import argparse
from contextlib import contextmanager
import csv
import html
import json
import math
from pathlib import Path
import socket
import struct
import time

FIELDS = ('pitch', 'roll', 'yaw', 'speed', 'altitude', 'volts', 'sats')
W, H = 640, 360
WHITE, AMBER = b'\xf4\xfa\xff', b'\xff\xb0\x36'
# Five rows of three pixels, stored as octal digits.
FONT = dict(zip('0123456789.- ABCDEFGHIKLMNOPRSTUVWY/',
    '75557 26227 71747 71717 55711 74717 74757 71111 75757 75717 00002 00700 00000 '
    '25755 65656 74447 65556 74647 74644 74557 55755 72227 55655 44447 57755 '
    '57775 75557 75744 75655 74717 72222 55557 55552 55775 55222 11244'.split()))


def label(frame, x, y, text, color=WHITE, width=W):
    for char in text:
        for row, bits in enumerate(FONT[char]):
            for col in range(3):
                if int(bits) & (4 >> col):
                    for line in range(3):
                        at = ((y+row*3+line)*width + x+col*3)*3
                        frame[at:at+9] = color*3
        x += 12


def picture(data, stale):
    pitch, roll, yaw, speed, alt, volts, sats = (data[k] for k in FIELDS)
    frame = bytearray(b'\x10\x1b\x2d' * (W*H))
    sky, ground = b'\x28\x65\x98'*W, b'\x49\x45\x34'*W
    a, b = math.sin(roll), math.cos(roll)
    for y in range(48, H-48):
        d = (y-H/2)*b - pitch*170
        if abs(a) < .00001:
            line = sky if d < 0 else ground
        else:
            cut = 3*max(0, min(W, round(W/2-d/a)))
            line = sky[:cut]+ground[cut:] if a > 0 else ground[:cut]+sky[cut:]
        frame[y*W*3:(y+1)*W*3] = line
    for x in (274, 333):
        for y in range(179,182):
            at = (y*W+x)*3
            frame[at:at+99] = AMBER*33
    label(frame, 18, 16, 'SIM  LINK LOST' if stale else 'SIM  LINK OK', AMBER if stale else WHITE)
    label(frame, 255, 16, f'HDG {round(math.degrees(yaw))%360:03}')
    label(frame, 474, 16, f'SATS {int(sats)}' if sats >= 0 else 'SATS --')
    label(frame, 18, 328, f'{speed:.1f} M/S')
    label(frame, 245, 328, f'ALT {alt:.0f} M')
    label(frame, 490, 328, f'{volts:.1f} V' if volts >= 0 else '-- V')
    return bytes(frame)


def values(row):
    data = {key: float(row[key]) for key in FIELDS}
    if any(not -100000 <= x <= 100000 for x in data.values()):
        raise ValueError('Invalid instrument value')
    return data


def packed(path):
    """tgemu replay/pack.py stores body quaternions and north/west/up positions."""
    import numpy as np
    with np.load(path, allow_pickle=False) as log:
        times, poses, positions, velocities = (log[k] for k in ('t','true','pos','vel'))
    n = len(times)
    if not n or times.shape != (n,) or poses.shape != (n,4) or positions.shape != (n,3) or velocities.shape != (n,3):
        raise ValueError('Invalid tgemu replay dimensions')
    if not all(np.isfinite(a).all() for a in (times,poses,positions,velocities)) or (np.diff(times)<0).any():
        raise ValueError('Invalid tgemu replay values')
    if times[-1]-times[0] > 86400:
        raise ValueError('Replay exceeds one day')
    due = 0.
    for i,t in enumerate(times-times[0]):
        if t < due and i != n-1:
            continue
        due = t + 1/60
        w,x,y,z = poses[i]
        y,z = -y,-z  # north/west/up to north/east/down
        yield float(t), values(dict(
            pitch=math.asin(max(-1,min(1,2*(w*y-x*z)))),
            roll=math.atan2(2*(w*x+y*z),1-2*(x*x+y*y)),
            yaw=math.atan2(2*(w*z+x*y),1-2*(y*y+z*z)),
            speed=math.hypot(*velocities[i,:2]), altitude=positions[i,2],
            volts=-1, sats=-1))


def camera_frame(f, previous, now, timed=False):
    # tgemu camera/video.h. Read the sequence again after copying each JPEG.
    f.seek(0)
    header = f.read(8)
    if len(header) != 8 or header[:4] != b'VDEO':
        raise ValueError('Expected a tgemu video file')
    newest = int.from_bytes(header[4:],'little')
    for number in range(newest, max(previous,newest-24), -1):
        offset = 24 + (number%24)*262208
        f.seek(offset)
        head = f.read(60)
        if len(head) != 60:
            continue
        seq,size,taken,due = struct.unpack_from('<IIqq',head)
        if seq != number or not 0 < size <= 262144 or due > now:
            continue
        image = f.read(size)
        f.seek(offset)
        if len(image) == size and f.read(8) == head[:8]:
            return number, (image,taken) if timed else image
    return previous,None


def camera_clock():
    return time.clock_gettime_ns(time.CLOCK_MONOTONIC)//1000


@contextmanager
def video_file(path):
    if not hasattr(time, 'clock_gettime_ns'):
        raise ValueError('Live camera requires the same POSIX host as tgemu')
    with open(path,'r+b',buffering=0) as f:
        size = f.seek(0,2)
        f.seek(0)
        if size != 24+24*262208 or f.read(4) != b'VDEO':
            raise ValueError('Expected a running tgemu camera video buffer')

        yield f


def camera(live, path):
    from live import video
    with video_file(path) as f:
        def feed(process):
            previous = heartbeat = 0
            deadline = time.monotonic()+5
            try:
                with process.stdin:
                    while process.poll() is None and time.monotonic()<deadline:
                        now = camera_clock()
                        # The producer only encodes JPEGs while a viewer is present.
                        if now >= heartbeat:
                            f.seek(8)
                            f.write(struct.pack('<q',now))
                            heartbeat = now+500000
                        previous,image = camera_frame(f,previous,now)
                        if image:
                            process.stdin.write(image)
                            process.stdin.flush()
                            deadline = time.monotonic()+5
                        else:
                            time.sleep(.005)
            except (OSError,ValueError):
                return

        video(live,['-f','mjpeg','-probesize','32','-analyzeduration','0',
                    '-threads','1','-i','pipe:0'],'tgemu camera',feed=feed,source_rate=True)


def records(path):
    if Path(path).suffix.lower() == '.npz':
        yield from packed(path)
        return
    last = -1
    with Path(path).open(newline='') as f:
        for row in csv.DictReader(f):
            t = float(row['seconds'])
            if not 0 <= t <= 86400 or t < last:
                raise ValueError('Expected ordered seconds within one day')
            last = t
            yield t, values(row)
    if last < 0:
        raise ValueError('No flight records')


def replay(path):
    while True:
        end = 0
        for t, data in records(path):
            yield t, data
            end = t
        yield end + 1, None


def receive(sock, data, last):
    for _ in range(128):
        try:
            payload = sock.recv(2048)
        except BlockingIOError:
            break
        try:
            data = values(json.loads(payload))
        except (KeyError, TypeError, ValueError, OverflowError, RecursionError):
            continue
        last = time.monotonic()
    return data,last


def source(live, rest):
    mode, _, arg = rest.partition(' ')
    if mode in ('fpv','fpv-raw'):
        from native.fpv import run
        return run(live,arg,raw=mode == "fpv-raw")
    if mode == 'camera':
        return camera(live,arg)
    if mode not in ('udp','replay'):
        raise ValueError('Use live flight udp PORT, live flight replay FILE or live flight camera FILE')
    with socket.socket(type=socket.SOCK_DGRAM) as sock:
        if mode == 'udp':
            sock.bind(('127.0.0.1', int(arg or 14550)))
            sock.setblocking(False)
        else:
            stream = replay(arg)
            due, row = next(stream)
        start = tick = time.monotonic()
        last = -math.inf
        data = dict.fromkeys(FIELDS, 0.)
        while True:
            live.check()
            now = time.monotonic()
            if mode == 'udp':
                data,last = receive(sock,data,last)
            else:
                while now-start >= due:
                    if row is None:
                        start = now
                    else:
                        data, last = row, start+due
                    due, row = next(stream)
            stale = now-last > .5
            live.say('Flight telemetry lost' if stale else 'Flight telemetry active')
            live.show(W,H,picture(data,stale),(1920,1080))
            tick = max(tick+1/30, now)
            live.wait(max(0, tick-time.monotonic()))


def dashboard(paths):
    runs = [list(records(p)) for p in paths]
    end = max(.001, *(r[-1][0] for r in runs))
    colors = ('#117cb5','#cc531d')
    yield '<!doctype html><meta charset="utf-8"><title>Flight comparison</title>'
    yield '<style>body{margin:3% auto;max-width:950px;font:16px system-ui;color:#123}svg{width:100%;background:#f1f5f8}</style>'
    yield '<h1>Flight telemetry</h1>'
    for p, run, color in zip(paths,runs,colors):
        gaps = [b[0]-a[0] for a,b in zip(run,run[1:])]
        yield (f'<p style="color:{color}">{html.escape(p.name)} · {len(run)} updates · '
               f'{sum(g>.5 for g in gaps)} gaps over 500 ms · longest {max(gaps,default=0):.3f} s</p>')
    for field, unit in zip(FIELDS, ('rad','rad','rad','m/s','m','V','satellites')):
        series = [(run,color) for run,color in zip(runs,colors)
                  if field not in ('volts','sats') or run[0][1][field] >= 0]
        if not series:
            continue
        samples = [d[field] for r,_ in series for _,d in r]
        low, high = min(samples), max(samples)
        yield f'<h3>{field} · {low:.2f} to {high:.2f} {unit}</h3><svg viewBox="0 0 900 120">'
        for run,color in series:
            last = -1
            points = []
            for t,d in run:
                x = 900*t/end
                y = 110-100*(d[field]-low)/(high-low or 1)
                if last >= 0 and t-last > .5:
                    yield f'<rect x="{900*last/end}" width="{900*(t-last)/end}" height="120" fill="{color}" opacity=".12"/>'
                points.append(f'{"M" if t-last>.5 else "L"}{x:.2f},{y:.2f}')
                last = t
            yield f'<path d="{" ".join(points)}" fill="none" stroke="{color}" stroke-width="2"/>'
        yield f'</svg><small>0 – {end:.2f} seconds · shaded gaps exceed 500 ms</small>'


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('recording', type=Path)
    parser.add_argument('other', nargs='?', type=Path)
    parser.add_argument('--html', type=Path, required=True)
    args = parser.parse_args()
    page = '\n'.join(dashboard([p for p in (args.recording,args.other) if p]))
    with args.html.open('x', encoding='utf-8') as f:
        f.write(page)
