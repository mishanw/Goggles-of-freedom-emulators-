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
import tempfile
import time

HOST = '127.0.0.1'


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
        failed = []
        try:
            await sim.begin()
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


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('checkout', type=Path)
    parser.add_argument('--scenario', default='standins')
    parser.add_argument('--port', type=int, default=14550)
    parser.add_argument('--seconds', type=float, default=15)
    parser.add_argument('--set', action='append', default=[], metavar='NAME=VALUE')
    parser.add_argument('--check', action='store_true')
    parser.add_argument('--record', type=Path)
    args = parser.parse_args()
    if not 1 <= args.port <= 65535 or not 0 < args.seconds <= 86400:
        parser.error('Expected a valid UDP port and a duration up to one day')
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
