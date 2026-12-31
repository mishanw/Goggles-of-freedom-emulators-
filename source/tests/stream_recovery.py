"""Check stale picture removal, recovery and shutdown with real HDZero IQ."""
import pathlib
import socket
import subprocess
import sys
import tempfile
import time

sys.path.insert(0, str(pathlib.Path(__file__).resolve().parents[1]))
import hostdecode
import live


def expect(source, kind):
    deadline = time.monotonic() + 3
    while time.monotonic() < deadline:
        source._next()
        if source.now[0] == kind:
            return
    raise AssertionError((kind, source.now[0], source.status()))


with tempfile.TemporaryDirectory() as tmp:
    base = pathlib.Path(tmp)/'card'
    subprocess.run([hostdecode.DROID/'kp_gen', base, '--hdz', '--seconds', '.4',
                    '--mhz', '5770', '--centre', '5770'], check=True)
    data = base.with_suffix('.cs16').read_bytes()

with socket.socket() as probe:
    probe.bind(('127.0.0.1', 0))
    addr = probe.getsockname()

source = live.Live(type('Guest', (), {})())
try:
    # A slow reader receives only the newest pending picture.
    source.streaming = True
    source.what = 'iq test'
    source.show(2, 2, bytes(12), (2, 2))
    source.show(2, 2, bytes([1])*12, (2, 2))
    expect(source, 1)
    assert source.now[5] == bytes([1])*12 and '1 replaced' in source.status()
    source.stop()
    expect(source, 2)
    # Slow file and guest replays have no live signal deadline.
    source.show(2, 2, bytes(12), (2, 2))
    expect(source, 1)
    assert source.last_picture is None
    source.start(f'iq hdzero {addr[1]}')
    for _ in range(100):
        try:
            sender = socket.create_connection(addr, timeout=3)
            break
        except ConnectionRefusedError:
            time.sleep(.02)
    else:
        raise AssertionError('No listener')
    with sender:
        sender.sendall(data[:len(data)//2])
        expect(source, 1)
        assert 'last decoded' in source.status()
        expect(source, 2)
        assert source.rate() == 0 and 'waiting for picture' in source.status()
        sender.sendall(data[len(data)//2:])
        expect(source, 1)
    expect(source, 2)
    with socket.create_connection(addr, timeout=3) as sender:
        sender.sendall(data[:len(data)//2])
        expect(source, 1)
        worker = source.thread
        source.start('off')
        assert not worker.is_alive() and source.child is None
        assert source.status() == 'live = off'
finally:
    source.close()
print('Stall, resume, reconnect and live off passed')
