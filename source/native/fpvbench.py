"""Measure a combined tgemu camera and telemetry stream under load."""
import argparse
from pathlib import Path
import socket
import subprocess
import sys
import tempfile
import time

sys.path.insert(0,str(Path(__file__).resolve().parents[1]))
import g3emu
import live
from native import guestbench
from native.display_probe import measure


def trial(emu, source, args, folder, index, delay):
    path = folder / f'video-{index}'
    with socket.socket(type=socket.SOCK_DGRAM) as sock:
        sock.bind(('127.0.0.1',0))
        port = str(sock.getsockname()[1])
    cmd = [sys.executable,'-I',Path(__file__).with_name('tg_link.py'),args.checkout,
           '--camera',args.camera,'--video',path,'--port',port,'--seconds','11',
           '--set','flight=tour','--set','wait=0','--set','seed=7',
           '--set',f'video_delay={max(delay,0)}','--set','wifi_busy=50','--set','wifi_signal=-85',
           '--set','wifi_seed=7','--set','wifi_stall_at=[4.5,600]']
    mode = 'fpv'
    if delay == -1:
        mode = 'fpv-raw'
        path = folder / f'raw-{index}'
        cmd += ['--raw',path]
    events = []
    source.tell = events.append
    with subprocess.Popen(cmd) as sim:
        try:
            limit = time.monotonic()+5
            while not path.exists() or path.stat().st_size == 0:
                if sim.poll() is not None or time.monotonic()>limit:
                    raise RuntimeError('No camera output')
                time.sleep(.05)
            source.start(f'flight {mode} {port} {path}')
            while 'Flight telemetry active' not in events:
                if sim.poll() is not None or time.monotonic()>limit:
                    raise RuntimeError(events)
                time.sleep(.05)
            # Take off before timing, and include a stall in the measurement.
            time.sleep(3)
            result = measure(emu,source,150)
            print(args.model,index,delay,result,round(source.rate(),2),'fps',events,flush=True)
            if args.shots:
                args.shots.mkdir(parents=True,exist_ok=True)
                time.sleep(.2)
                emu.qmp('screendump',filename=str((args.shots/f'{args.model}-{index}.ppm').resolve()),format='ppm')
            if sim.wait():
                raise RuntimeError('Simulation failed')
            if events.count('Flight telemetry active') < 2:
                raise RuntimeError('Missing telemetry loss or recovery')
            return result
        finally:
            source.stop()


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('model', choices=['g2','g3'])
    parser.add_argument('disks',type=Path)
    parser.add_argument('checkout',type=Path)
    parser.add_argument('camera',type=Path)
    parser.add_argument('--panel',type=Path)
    parser.add_argument('--shots',type=Path)
    parser.add_argument('--fpv-native',action='store_true',help='1280x576 including the guest button strip')
    parser.add_argument('--require-40',action='store_true',help='require camera p95 below 40 ms and 95%% coverage')
    parser.add_argument('--delays',type=int,nargs='+',default=[40,0,-1,-1,-1],
                        help='JPEG delay in ms, or -1 for raw')
    args = parser.parse_args()
    if any(d < -1 or d > 500 for d in args.delays):
        parser.error('Use -1 or delays between 0 and 500 ms')
    failed = []
    g3emu.MODEL = args.model
    with tempfile.TemporaryDirectory() as work:
        emu = g3emu.Emu(work,disks=str(args.disks.resolve()),size=(1280,576 if args.fpv_native else 720))
        source = live.Live(emu)
        try:
            emu.on().ready()
            if args.panel:
                guestbench.use_panel(emu,args.panel)
            time.sleep(3)
            for i,delay in enumerate(args.delays):
                result = trial(emu,source,args,Path(work),i,delay)
                if result['camera_p95_ms'] >= 40 or result['observed'] < .95*150:
                    failed.append(i)
        finally:
            source.close()
            if emu.p and emu.p.poll() is None:
                emu.power_cut()
    if args.require_40 and failed:
        raise SystemExit(f'Camera timing or coverage missed in trials {failed}')


if __name__ == '__main__':
    main()
