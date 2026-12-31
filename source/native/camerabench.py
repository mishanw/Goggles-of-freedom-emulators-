"""Use a local tgemu camera executable and generated poses, without a flight log."""
import argparse
from concurrent.futures import ThreadPoolExecutor
import math
from pathlib import Path
import struct
import subprocess
import sys
import tempfile
import threading
import time

import numpy as np

sys.path.insert(0, str(Path(__file__).resolve().parents[1]))
import g3emu
import live
from native import guestbench, flight
from native.display_probe import measure


def poses(pipe, done):
    start = time.monotonic()
    while not done.is_set():
        now = time.monotonic()
        t = now-start
        pipe.write(struct.pack('<10d',flight.camera_clock()/1e6,2*t,0,5,math.cos(t/8),0,0,math.sin(t/8),20,40))
        pipe.flush()
        done.wait(.005)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('model', choices=['g2','g3'])
    parser.add_argument('disks', type=Path)
    parser.add_argument('camera', type=Path)
    parser.add_argument('--panel', type=Path)
    args = parser.parse_args()
    g3emu.MODEL = args.model
    with tempfile.TemporaryDirectory() as work:
        emu = g3emu.Emu(work, disks=str(args.disks.resolve()), size=(1280,720))
        source = live.Live(emu)
        try:
            emu.on().ready()
            if args.panel:
                guestbench.use_panel(emu,args.panel)
            time.sleep(3)
            path = Path(work)/'test.npz'
            t = np.arange(0,6,.004)
            z = np.zeros_like(t)
            np.savez(path,t=t,true=np.column_stack((np.cos(t/8),z,z,np.sin(t/8))),
                     pos=np.column_stack((2*t,z,z+5)),vel=np.column_stack((z+2,z,z)))
            source.start('flight replay '+str(path))
            print(args.model,'packed',measure(emu,source,120), flush=True)
            source.stop()
            video = Path(work)/'video'
            done = threading.Event()
            with subprocess.Popen([args.camera.resolve(),video,'1','1'],stdin=subprocess.PIPE,
                                  stdout=subprocess.DEVNULL) as camera, ThreadPoolExecutor(1) as pool:
                writer = pool.submit(poses,camera.stdin,done)
                try:
                    time.sleep(1)
                    source.start('flight camera '+str(video))
                    print(args.model,'camera',measure(emu,source,100), flush=True)
                finally:
                    done.set()
                    camera.terminate()
                    source.stop()
                writer.result()
        finally:
            source.close()
            if emu.p and emu.p.poll() is None:
                emu.power_cut()


if __name__ == '__main__':
    main()
