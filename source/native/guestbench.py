"""Run from source/ with python3 -I native/guestbench.py g2 DISKS [--streams]."""
import argparse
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
            result = measure(emu, source, 40)
            sender.result()
            print(g3emu.MODEL, kind, options, result, flush=True)
    finally:
        source.stop()


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('model', choices=['g2','g3'])
    parser.add_argument('disks', type=Path)
    parser.add_argument('--count', type=int, default=30)
    parser.add_argument('--streams', action='store_true')
    args = parser.parse_args()
    g3emu.MODEL = args.model
    with tempfile.TemporaryDirectory(prefix='gofbench-') as work:
        folder = Path(work)
        if args.streams:
            fixtures(folder)
        emu = g3emu.Emu(work, disks=str(args.disks.resolve()), size=(1280,720))
        source = live.Live(emu)
        try:
            emu.on().ready()
            time.sleep(3)
            print(args.model, 'HVF' if emu.fast else 'TCG', measure(emu, source, args.count), flush=True)
            if args.streams:
                run_stream(emu, source, 'iqp', folder/'analog.iqp', '')
                run_stream(emu, source, 'analog', folder/'analog.cs16', 'gain=75 noise=1 seed=7')
                run_stream(emu, source, 'hdzero', folder/'hd.cs16', 'mute=40 period=250')
        finally:
            source.close()
            if emu.p and emu.p.poll() is None:
                emu.power_cut()


if __name__ == '__main__':
    main()
