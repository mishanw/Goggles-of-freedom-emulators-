"""Plays a recorded session (tools/replay.py) back while the recorder runs, and compares what the recorder wrote with the log it was given. usage: replay.py <folder with full/ and replay/> <picture.png> [seconds] [picture at second]"""
from common import *
import re, statistics
inb, pic, secs = sys.argv[1], sys.argv[2], float(sys.argv[3]) if len(sys.argv) > 3 else 80; at = float(sys.argv[4]) if len(sys.argv) > 4 else secs - 14
b = installed('replay', inb, 'full', {'black_hole': 'record=With everything'}); w = f'{WORK}/replay'; copy_disks(b, w); e = on(w)
say('recorder runs:', e.wait('pidof recorder', 90, 1), f'{e.uptime():.0f} s after power-on'); shot = 0
while e.uptime() < secs:
    if not shot and e.uptime() > at: e.shot(pic); shot = 1
    time.sleep(1)
out = e.sh('sync; cat /data/tinkerglass/data/black_hole/*.csv')[1]; say(e.sh('dmesg | grep g3play')[1].strip()[-200:]); e.power_cut()
# every reading against the log lines it came from: same values, same order, none missing, and the same time apart
sys.path.insert(0, os.path.join(os.path.dirname(g3emu.__file__), 'tools')); from tgbb import SYSTEM, STAMP; from datetime import datetime
src = {}; first = None; bad = 0
for l in open(f'{inb}/replay/system.log', errors='replace'):
    m = STAMP.match(l); t = datetime.strptime('2024-' + m[1], '%Y-%m-%d %H:%M:%S.%f').timestamp() if m else None; first = first or t
    for rx, names in SYSTEM:
        q = rx.search(l)
        if q and t:
            for (n, u, div), v in zip(names, q.groups()): src.setdefault(n, []).append((t - first, float(v) / div))
got = {}
for r in (l.split(',') for l in out.splitlines()):
    if len(r) == 8 and r[1] == 'metric' and r[5] == 'ok': got.setdefault(r[2], []).append(((int(r[0]) - int(r[7] or 0)) / 1000, float(r[3])))
for n, a in src.items():
    b = got.get(n, []); va, vb = [v for _, v in a], [v for _, v in b]; k = next((i for i in range(len(va) - len(vb), -1, -1) if va[i:i + len(vb)] == vb), None) if vb else None
    off = [y[0] - x[0] for x, y in zip(a[k:], b)] if k is not None else []; good = k is not None; bad += not good
    say(f'{"OK     " if good else "PROBLEM"} {n}: {len(vb)} readings of {len(va)} in the log' + (f', the first {k} came before the recorder, {len(va) - k - len(vb)} after it stopped; time against the log varies by {max(off) - min(off):.2f} s' if good else ', values or order differ'))
say('problems:', bad)
