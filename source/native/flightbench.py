"""Exercise tgemu, link cuts, impaired Wi-Fi, replay and the G2/G3 framebuffer."""
import argparse
from pathlib import Path
import socket
import subprocess
import sys
import tempfile
import time

sys.path.insert(0, str(Path(__file__).resolve().parents[1]))
import g3emu
import live
from native import flight, guestbench
from native.display_probe import measure


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('model', choices=['g2','g3'])
    parser.add_argument('disks', type=Path)
    parser.add_argument('checkout', type=Path)
    parser.add_argument('--panel', type=Path)
    args = parser.parse_args()
    g3emu.MODEL = args.model
    with tempfile.TemporaryDirectory() as work:
        emu = g3emu.Emu(work, disks=str(args.disks.resolve()), size=(1280,720))
        events = []
        source = live.Live(emu, events.append)
        try:
            emu.on().ready()
            if args.panel:
                guestbench.use_panel(emu, args.panel)
            time.sleep(3)
            runs = []
            for name, options in [('cuts',['--check']), ('busy', ['--set','wifi_busy=50',
                    '--set','wifi_signal=-85','--set','wifi_seed=7','--set','wifi_stall_at=[2,600]'])]:
                events.clear()
                path = Path(work)/(name+'.csv')
                runs.append(path)
                with socket.socket(type=socket.SOCK_DGRAM) as sock:
                    sock.bind(('127.0.0.1',0))
                    port = str(sock.getsockname()[1])
                source.start('flight udp '+port)
                command = [sys.executable,'-I',Path(__file__).with_name('tg_link.py'),args.checkout,
                           '--seconds','2' if name == 'cuts' else '5','--record',path,'--port',port,*options]
                with subprocess.Popen(command) as sim:
                    deadline = time.monotonic()+10
                    while 'Flight telemetry active' not in events and sim.poll() is None and time.monotonic()<deadline:
                        time.sleep(.05)
                    if 'Flight telemetry active' not in events:
                        raise RuntimeError(events)
                    result = measure(emu,source,180 if name == 'cuts' else 120)
                    if sim.wait():
                        raise RuntimeError('tgemu scenario failed')
                source.stop()
                print(args.model,name,result,events,flush=True)
                if name == 'cuts' and events.count('Flight telemetry active') < 4:
                    raise RuntimeError('Missing link recovery')
            source.start('flight replay '+str(runs[0]))
            print(args.model,'replay',measure(emu,source,120),flush=True)
            source.stop()
            start = time.perf_counter()
            page = '\n'.join(flight.dashboard(runs))
            print('dashboard',len(page),'characters',round((time.perf_counter()-start)*1000,2),'ms')
        finally:
            source.close()
            if emu.p and emu.p.poll() is None:
                emu.power_cut()


if __name__ == '__main__':
    main()
