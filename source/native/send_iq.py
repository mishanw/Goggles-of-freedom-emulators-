"""Send one centered 40 MS/s little-endian CS16 recording to live iq MODE PORT."""
import argparse
from pathlib import Path
import socket
import time

RATE = 160_000_000
BLOCK = 131072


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
    if not 1024 <= args.port <= 65535 or args.recording.stat().st_size % 4:
        parser.error('Expected port 1024-65535 and complete I/Q pairs')
    with args.recording.open('rb') as f, socket.create_connection(('127.0.0.1', args.port), timeout=5) as s:
        send(s, f)
