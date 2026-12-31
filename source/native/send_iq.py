"""Send centered 40 MS/s CS16 or analog IQP1 to live iq MODE PORT."""
import argparse
from pathlib import Path
import socket
import struct
import time

RATE = 160_000_000
BLOCK = 131072


def iqp_frames(f):
    """Compact recordings, with payload length determined by each IQP1 header."""
    while header := f.read(16):
        if len(header) != 16:
            raise ValueError('Truncated IQP header')
        magic, _, fmt, _, n, _, lost = struct.unpack('<4sHBBHHI', header)
        kind = fmt & 15
        if magic != b'IQP1' or not 1 <= kind <= 5 or n > 65520:
            raise ValueError('Expected analog IQP1 format 1 through 5')
        size = n * (0,1,1,2,8,2)[kind]
        if n:
            size += {3:4, 5:16}.get(kind, 0)
        payload = f.read(size)
        if len(payload) != size:
            raise ValueError('Truncated IQP payload')
        yield header + payload, n, lost


def send_iqp(client, f, timestamps=None):
    client.setsockopt(socket.IPPROTO_TCP, socket.TCP_NODELAY, 1)
    start = time.monotonic()
    total = 0
    for block, n, lost in iqp_frames(f):
        total += n + lost
        delay = start + total / 15_360_000 - time.monotonic()
        if delay > 0:
            time.sleep(delay)
        if timestamps is not None:
            timestamps.append(time.monotonic())
        client.sendall(block)
    elapsed = time.monotonic() - start
    client.shutdown(socket.SHUT_WR)
    while client.recv(4096):
        pass
    return elapsed


def send(client, f, timestamps=None):
    client.setsockopt(socket.IPPROTO_TCP, socket.TCP_NODELAY, 1)
    start = time.monotonic()
    total = 0
    while block := f.read(BLOCK):
        delay = start + total / RATE - time.monotonic()
        if delay > 0:
            time.sleep(delay)
        if timestamps is not None:
            timestamps.append(time.monotonic())
        client.sendall(block)
        total += len(block)
    elapsed = time.monotonic() - start
    client.shutdown(socket.SHUT_WR)
    while client.recv(4096):
        pass
    return elapsed


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('port', type=int)
    parser.add_argument('recording', type=Path)
    args = parser.parse_args()
    packed = args.recording.suffix.lower() == '.iqp'
    if not 1024 <= args.port <= 65535 or (not packed and args.recording.stat().st_size % 4):
        parser.error('Expected port 1024-65535 and complete I/Q pairs')
    with args.recording.open('rb') as f, socket.create_connection(('127.0.0.1', args.port), timeout=5) as s:
        (send_iqp if packed else send)(s, f)
