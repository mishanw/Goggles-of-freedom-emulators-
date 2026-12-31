"""Run from source/ with python3 -I native/guestbench.py g2 DISKS [--streams]."""
import argparse
import json
from concurrent.futures import ThreadPoolExecutor
from pathlib import Path
import socket
import subprocess
import sys
import tempfile
import time

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT))
import g3emu
import hostdecode
import live
from native.display_probe import measure
from native.send_iq import send, send_iqp


STREAM_COUNT = 40


def fixtures(folder):
    sys.path.insert(0, str(ROOT/'tools'))
    import iqconv
    for name, flags in [('analog', ['--frames','30']), ('hd', ['--hdz','--seconds','1','--snr','28'])]:
        subprocess.run([hostdecode.DROID/'kp_gen', folder/name, '--mhz','5770','--centre','5770', *flags],
                       check=True)
    iqconv.analog(str(folder/'analog.cs16'), str(folder/'analog.iqp'))


def run_stream(emu, source, kind, path, options):
    with socket.socket() as probe:
        probe.bind(('127.0.0.1',0))
        addr = probe.getsockname()

    def play():
        for _ in range(100):
            try:
                client = socket.create_connection(addr,timeout=6)
                break
            except ConnectionRefusedError:
                time.sleep(.02)
        else:
            raise RuntimeError('No IQ listener')
        with client, path.open('rb') as f:
            (send_iqp if kind == 'iqp' else send)(client,f)

    source.start(f'iq {kind} {addr[1]} {options}')
    try:
        with ThreadPoolExecutor(1) as pool:
            sender = pool.submit(play)
            result = measure(emu, source, STREAM_COUNT)
            sender.result()
            return result
    finally:
        source.stop()


def use_panel(emu, panel):
    # Only the disposable VM sees this mount. Leave packaged disks alone.
    target = '/data/local/tmp/bench-panel'
    emu.push(str(panel), target)
    emu.sh(f'chmod 755 {target} && mount -o bind {target} /system/bin/g3panel && '
           'setprop ctl.restart g3panel', check=True)
    if not emu.wait(f'cmp {target} /proc/$(pidof g3panel)/exe', limit=15):
        raise RuntimeError('Guest did not start the requested panel')


def compare(current, previous):
    for key in ('model', 'accelerator', 'count', 'streams'):
        if current[key] != previous[key]:
            raise ValueError(f'Incompatible benchmark setting: {key}')
    for name, row in current['results'].items():
        old = previous['results'][name]
        yield name, {k: round(row[k]-old[k], 2) for k in
                     ('median_ms','p95_ms','dumps','capture_ms','observed','visible') if k in row}


def failures(results, limit, coverage):
    for name, row in results.items():
        seen = row['visible'] if name == 'idle' else row['observed']
        total = row['requested'] if name == 'idle' else STREAM_COUNT
        if limit is not None and row['p95_ms'] >= limit:
            yield f'{name}: p95 reached or exceeded {limit} ms'
        if 100*seen < coverage*total:
            yield f'{name}: observed {seen}/{total}, below {coverage}%'


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('model', choices=['g2','g3'])
    parser.add_argument('disks', type=Path)
    parser.add_argument('--count', type=int, default=30)
    parser.add_argument('--streams', action='store_true')
    parser.add_argument('--panel', type=Path, help='try a local g3panel in the temporary guest')
    parser.add_argument('--save', type=Path, help='write a JSON report')
    parser.add_argument('--compare', type=Path, help='show changes from a saved report')
    parser.add_argument('--p95-below', type=float, metavar='MS')
    parser.add_argument('--min-coverage', type=int, default=0, metavar='PERCENT')
    args = parser.parse_args()
    if not 0 <= args.min_coverage <= 100 or (args.p95_below is not None and not args.p95_below > 0):
        parser.error('expected coverage 0–100 and a positive p95 limit')
    previous = json.loads(args.compare.read_text()) if args.compare else None
    results = {}
    g3emu.MODEL = args.model
    with tempfile.TemporaryDirectory(prefix='gofbench-') as work:
        folder = Path(work)
        if args.streams:
            fixtures(folder)
        emu = g3emu.Emu(work, disks=str(args.disks.resolve()), size=(1280,720))
        source = live.Live(emu)
        try:
            emu.on().ready()
            if args.panel:
                use_panel(emu, args.panel)
            time.sleep(3)
            report = dict(model=args.model, accelerator='HVF' if emu.fast else 'TCG',
                          count=args.count, streams=args.streams, results=results)
            results['idle'] = measure(emu, source, args.count)
            if args.streams:
                results['iqp'] = run_stream(emu, source, 'iqp', folder/'analog.iqp', '')
                results['analog'] = run_stream(emu, source, 'analog', folder/'analog.cs16', 'gain=75 noise=1 seed=7')
                results['hdzero'] = run_stream(emu, source, 'hdzero', folder/'hd.cs16', 'mute=40 period=250')
        finally:
            source.close()
            if emu.p and emu.p.poll() is None:
                emu.power_cut()

    print(json.dumps(report, indent=2))
    if args.save:
        args.save.write_text(json.dumps(report, indent=2)+'\n')
    if previous is not None:
        for name, delta in compare(report, previous):
            print(name, 'change', delta)
    problems = list(failures(results, args.p95_below, args.min_coverage))
    if problems:
        raise SystemExit('\n'.join(problems))


if __name__ == '__main__':
    main()
