"""Run an optional local tgemu checkout with a loopback goggles sink.
SPDX-License-Identifier: AGPL-3.0-or-later
"""
import argparse
import asyncio
import csv
import json
import os
from pathlib import Path
import socket
import sys
import struct
import tempfile
import time

HOST = '127.0.0.1'


async def render(sim, args):
    """Drive the standalone camera from this flight's sight datagrams."""
    from chain.field import HOME, metres
    loop = asyncio.get_running_loop()
    with socket.socket(type=socket.SOCK_DGRAM) as sight:
        sight.bind((HOST,sim.ports['sight']))
        sight.setblocking(False)
        env = dict(os.environ)
        env.pop('TGEMU_RAW',None)
        env.setdefault('OMP_NUM_THREADS','4')
        env.setdefault('OMP_WAIT_POLICY','passive')
        if args.raw:
            env['TGEMU_RAW'] = str(args.raw)
        camera = await asyncio.create_subprocess_exec(
            args.camera.resolve(), args.video, str(sim.set.get('seed',1)), '1',
            stdin=asyncio.subprocess.PIPE, stdout=asyncio.subprocess.DEVNULL, env=env)
        epoch = time.clock_gettime(time.CLOCK_MONOTONIC) - time.monotonic() + sim.start
        try:
            while True:
                packet = await loop.sock_recv(sight, 2048)
                if len(packet) != 144:
                    continue
                state = struct.unpack('<18d',packet)
                east,north = metres(state[15],state[14])
                camera.stdin.write(struct.pack('<10d',epoch+state[0],east,north,state[16]-HOME[2]+.15,
                    *state[7:11],sim.set.get('camera_angle',25),sim.set.get('video_delay',40)))
                await camera.stdin.drain()
        finally:
            camera.stdin.close()
            if camera.returncode is None:
                camera.terminate()
            await camera.wait()


async def bridge(args, folder):
    from chain import crsf, run

    class Flight(run.Run):
        async def start_part(self, name):
            if name != 'goggles':
                await super().start_part(name)

    settings = run.words(args.set)
    settings['goggles'] = 'home'
    if 'board' in settings or 'board' in run.load(args.scenario, settings, check=False)['parts']:
        raise ValueError('Choose a scenario without a USB board')
    sim = Flight(args.scenario, settings, folder=folder)
    if args.camera and 'camera' in sim.parts:
        raise ValueError('The external camera needs a scenario without a camera part')
    received = 0
    started = time.monotonic()
    fields = dict(pitch=0., roll=0., yaw=0., speed=0., altitude=0., volts=0., sats=0)
    with socket.socket(type=socket.SOCK_DGRAM) as sock, (folder/'flight.csv').open('w', newline='') as out:
        sock.bind((HOST, sim.ports['wifi']))
        sock.setblocking(False)
        writer = csv.writer(out)
        writer.writerow(['seconds', *fields])

        def receive():
            nonlocal received
            data = sock.recv(2048)
            if not crsf.is_frame(data):
                return
            kind = data[2]
            if kind == crsf.ATTITUDE and len(data) == 10:
                fields.update(zip(('pitch','roll','yaw'), crsf.attitude(data)))
            elif kind == crsf.GPS and len(data) == 19:
                gps = crsf.position(data)
                fields.update(speed=gps['speed'], altitude=gps['alt'], sats=gps['sats'])
            elif kind == crsf.BATTERY and len(data) >= 6:
                fields['volts'] = int.from_bytes(data[3:5], 'big') / 10
            else:
                return
            elapsed = round(time.monotonic()-started, 5)
            writer.writerow([elapsed, *fields.values()])
            received += 1
            sock.sendto(json.dumps(fields).encode(), (HOST, args.port))

        loop = asyncio.get_running_loop()
        loop.add_reader(sock, receive)
        renderer = asyncio.create_task(render(sim,args)) if args.camera else None
        failed = []
        try:
            await sim.begin()
            if renderer:
                await asyncio.wait([renderer], timeout=args.seconds)
                if renderer.done():
                    renderer.result()
            else:
                await asyncio.sleep(args.seconds)
            if args.check:
                for hop in sim.hops:
                    before = received
                    await sim.control(dict(hop=hop, on=False))
                    await asyncio.sleep(.35)
                    settled = received
                    await asyncio.sleep(.8)
                    during = received - settled
                    await sim.control(dict(hop=hop, on=True))
                    last = received
                    await asyncio.sleep(1.5)
                    recovered = received - last
                    # The backpack forks upstream of the transmitter bay.
                    ok = (during > 0) == (hop == 'bay') and recovered > 0 and before > 0
                    print(hop, 'during', during, 'after', recovered, 'PASS' if ok else 'FAIL', flush=True)
                    if not ok:
                        failed.append(hop)
                # Confirm each link actually dropped frames rather than inferring
                # a successful cut just from silence at the display.
                with (folder/'log.jsonl').open() as log:
                    cuts = {row['hop'] for line in log if line.endswith('\n')
                            and (row := json.loads(line)).get('drop') == 'cut'}
                if cuts != set(sim.hops):
                    failed.append(f'logged cuts {sorted(cuts)}')
            missing = set(sim.parts) - {'goggles'} - sim.processes.keys()
            print(received, 'updates in', round(time.monotonic()-started, 2), 's', flush=True)
            if not received or failed or missing or sim.ended.is_set():
                raise SystemExit(f'Check failed: missing parts {sorted(missing)}, failed cuts {failed}, updates {received}')
        finally:
            loop.remove_reader(sock)
            await sim.stop()
            if renderer:
                renderer.cancel()
                try:
                    await renderer
                except asyncio.CancelledError:
                    pass


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('checkout', type=Path)
    parser.add_argument('--scenario', default='standins')
    parser.add_argument('--port', type=int, default=14550)
    parser.add_argument('--seconds', type=float, default=15)
    parser.add_argument('--set', action='append', default=[], metavar='NAME=VALUE')
    parser.add_argument('--check', action='store_true')
    parser.add_argument('--record', type=Path)
    parser.add_argument('--camera', type=Path, help='standalone tgemu camera executable')
    parser.add_argument('--video', type=Path, help='new shared video file')
    parser.add_argument('--raw', type=Path, help='additional new raw RGB buffer before link simulation')
    args = parser.parse_args()
    if args.raw and not args.camera:
        parser.error('--raw requires --camera and --video')
    if bool(args.camera) != bool(args.video):
        parser.error('Use --camera and --video together')
    if not 1 <= args.port <= 65535 or not 0 < args.seconds <= 86400:
        parser.error('Expected a valid UDP port and a duration up to one day')
    if args.video:
        if not args.camera.is_file():
            parser.error('Camera executable missing')
        if args.raw and (args.raw == args.video or args.raw.exists()):
            parser.error('Use distinct new video and raw file names')
        args.video.touch(mode=0o600, exist_ok=False)
        if args.raw:
            args.raw.touch(mode=0o600, exist_ok=False)
    os.environ.setdefault('TGEMU_JOBS', str(os.cpu_count() or 1))
    sys.path.insert(0, str(args.checkout.resolve()))
    with tempfile.TemporaryDirectory(prefix='gof-') as tmp:
        folder = Path(tmp)
        try:
            asyncio.run(bridge(args, folder))
        except BaseException:
            for log in folder.glob('*.txt'):
                if log.stat().st_size:
                    print(log.name, log.read_text(errors='replace')[-600:], file=sys.stderr)
            raise
        if args.record:
            with args.record.open('xb') as dest:
                with (folder/'flight.csv').open('rb') as src:
                    while chunk := src.read(65536):
                        dest.write(chunk)


if __name__ == '__main__':
    main()
