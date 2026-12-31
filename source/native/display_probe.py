"""Opt-in RGB queue to QEMU framebuffer measurement. SPDX-License-Identifier: MIT"""
import statistics
import tempfile
import time
from pathlib import Path


def pattern(number):
    # Eight bits followed by their complement. Avoid the menu and button strip.
    word = (number << 8) | (number ^ 255)
    line = b''.join(bytes([210 if word >> bit & 1 else 40]) * 60 * 3 for bit in range(16))
    return line * 540


def visible(path, number):
    with open(path, 'rb') as f:
        if f.readline().strip() != b'P6':
            raise ValueError('Expected a QEMU PPM screen dump')
        w, h = map(int, f.readline().split())
        if f.readline().strip() != b'255':
            raise ValueError('Unexpected PPM depth')
        offset = f.tell()
        video = min(w, h * 16 // 9)
        expected = (number << 8) | (number ^ 255)
        votes = 0
        for y in (3, 4, 5, 6, 7):
            f.seek(offset + (h*y//10) * w * 3)
            line = f.read(video*3)
            if len(line) != video*3:
                return False
            bits = sum((line[((2*i+1)*video//32)*3+1] > 125) << i for i in range(16))
            votes += bits == expected
        return votes >= 2


def measure(emu, live, count=30):
    if not 2 <= count <= 200:
        raise ValueError('Choose 2 to 200 pictures')
    if live.what:
        if live.what.split()[0].lower() not in ('flight', 'iq', 'receiver', 'file', 'file-rate', 'avatar-pc', 'ascent-pc'):
            raise ValueError('Use live off or flight, a host IQ, receiver, file or -pc source')
        return track(emu, live, count)
    samples = []
    dumps = 0
    with tempfile.TemporaryDirectory(prefix='display-') as tmp:
        path = str(Path(tmp)/'frame.ppm')
        try:
            for i in range(count+1):
                number = (i * 73 + 37) % 256
                frame = pattern(number)
                start = time.monotonic()
                live.show(960, 540, frame, (1920,1080))
                while time.monotonic()-start < (1 if i else 4):
                    dumps += 1
                    emu.qmp('screendump', filename=path, format='ppm')
                    if visible(path, number):
                        if i:
                            samples.append(1000*(time.monotonic()-start))
                        break
                    time.sleep(.004)
                else:
                    if not i:
                        raise RuntimeError('Test pattern hidden. Close the menu or mod and retry.')
        finally:
            live.none()
    if len(samples) < 2:
        raise RuntimeError(f'Only {len(samples)} of {count} markers visible')
    return dict(visible=len(samples), requested=count, dumps=dumps, median_ms=round(statistics.median(samples),2),
                p95_ms=round(statistics.quantiles(samples,n=20,method='inclusive')[18],2))


def stamp(frame, width, height, size, number):
    """Two narrow bands at known display coordinates, inside all IQ layouts."""
    if width < 96 or height < 80 or size[0] < 960 or size[1] < 540:
        return frame
    pixels = bytearray(frame)
    word = (number << 8) | (number ^ 255)
    edges = [round(width*(.5 + (i-8)*60/size[0])) for i in range(17)]
    stripe = b''.join(bytes([210 if word >> i & 1 else 40]) *
                      (3*(edges[i+1]-edges[i])) for i in range(16))
    for offset in (-54, 54):
        mid = round(height*(.5+offset/size[1]))
        for y in range(mid-5,mid+6):
            at = (y*width+edges[0])*3
            pixels[at:at+len(stripe)] = stripe
    return pixels


def read_stamp(path):
    with open(path, 'rb') as f:
        if f.readline().strip() != b'P6':
            raise ValueError('Expected QEMU PPM')
        w, h = map(int, f.readline().split())
        if f.readline().strip() != b'255':
            raise ValueError('Expected 8-bit PPM')
        start = f.tell()
        video = min(w,h*16//9)
        for y in (45,55):
            f.seek(start + (h*y//100)*w*3)
            line = f.read(video*3)
            if len(line) < video*3:
                return None
            values = [line[(video*(17+2*i)//64)*3+1] for i in range(16)]
            if any(85 < v < 165 for v in values):
                continue
            bits = sum((v > 125) << i for i,v in enumerate(values))
            if (bits >> 8) == ((bits & 255) ^ 255):
                return bits >> 8
    return None


def track(emu, live, count):
    """Sample a running stream. An unseen marker may have fallen between polls."""
    sent, seen = {}, {}
    dumps = 0
    capture = 0.0

    def mark(w, h, frame, size):
        if len(sent) == count:
            return frame
        number = (len(sent)*73+37) % 256
        sent[number] = time.monotonic()
        return stamp(frame,w,h,size,number)

    with tempfile.TemporaryDirectory(prefix='display-') as tmp:
        path = str(Path(tmp)/'frame.ppm')
        with live.cv:
            live.mark = mark
        try:
            deadline = time.monotonic()+max(5, count/10)
            while time.monotonic() < deadline:
                with live.cv:
                    # No new evidence is possible until another picture arrives.
                    if not sent or next(reversed(sent)) in seen:
                        if len(sent) == count:
                            break
                        live.cv.wait(.05)
                        continue
                    if len(sent) == count and time.monotonic()-sent[next(reversed(sent))] > .3:
                        break
                start = time.monotonic()
                emu.qmp('screendump', filename=path, format='ppm')
                capture += time.monotonic()-start
                dumps += 1
                number = read_stamp(path)
                now = time.monotonic()
                with live.cv:
                    if number in sent:
                        seen.setdefault(number,1000*(now-sent[number]))
                # Bound repeated reads of a stale screen, including QMP time.
                time.sleep(max(.002, .011 - (now-start)))
        finally:
            with live.cv:
                live.mark = None
    if len(seen) < 2:
        raise RuntimeError(f'{len(seen)} of {len(sent)} markers observed. Check the source and close menus.')
    return dict(marked=len(sent), observed=len(seen), dumps=dumps,
                capture_ms=round(1000*capture,2),
                median_ms=round(statistics.median(seen.values()),2),
                p95_ms=round(statistics.quantiles(seen.values(),n=20,method='inclusive')[18],2))
