"""The battery pulled at EVERY moment of an install, update or removal: the machine is stopped again and again while Tinkerglass works, and its disks are copied as they
are (what the disks don't have yet is lost, as in a power cut). Then the goggles are started from each different copy. usage: snaps.py install|update|remove <folder> [n/m: only that part; or a list of states made before: 3,7,9]"""
from common import *
what, folder = sys.argv[1], sys.argv[2]; a3 = sys.argv[3] if len(sys.argv) > 3 else '1/1'; n, m = map(int, a3.split('/')) if '/' in a3 else (0, 0); w0 = f'{WORK}/snap-{what}-0'; S = f'{WORK}/snap-{what}-s'
if n == 1:
    shutil.rmtree(S, True)
    if what == 'install': shutil.rmtree(w0, True); os.makedirs(w0); e = g3emu.Emu(w0); e.set_inbox(folder); e.on(); e.ready(90); unpack(e)
    else: shutil.rmtree(w0, True); shutil.copytree(installed('snap-' + what, folder, 'full'), w0); e = on(w0, append='g3.noboot'); what == 'update' and unpack(e, 'other')
    e.sh('sync'); time.sleep(2); c = f'{STAGE}/files/bin/tgd commit {STAGE}' if what != 'remove' else f'{T} uninstall'
    e.c.sendall(f'60 {c}; sync; echo finished > /dev/kmsg\n'.encode()); last = {}; k = same = 0; t0 = time.time(); os.makedirs(S)
    while time.time() - t0 < 300:
        e.qmp('stop'); fin = 'finished' in e.console(); h = {d: digest(f'{w0}/{d}.img') for d in ('vendor', 'cache')}
        if h != last: last = h; copy_disks(w0, f'{S}/{k}'); k += 1
        e.qmp('cont')
        if fin: break
        time.sleep(.004)
    e.power_cut(); say(f'{what}: {k} different states of the disks, {time.time() - t0:.0f} s'); open(f'{S}/ready', 'w').close()
while not os.path.exists(f'{S}/ready'): time.sleep(1)
allk = sorted((int(x) for x in os.listdir(S) if x.isdigit())); bad = 0; sysd = digest(f'{w0}/system.img'); count = 0
for k in allk[n - 1::m] if m else map(int, a3.split(',')):
    w = f'{S}/{k}'; f = fsck(w, 'vendor', 'cache', 'data'); count += 1
    try: e = on(w, append='g3.noboot')
    except RuntimeError as x: say(f'{what} {k}: DOES NOT START: {str(x)[:200]}'); bad += 1; continue
    s = stock_files(e); p = 'stock' if e.sh('pidof dji_glasses')[0] == 0 else 'none'; v = e.sh('ls -A /vendor/tinkerglass 2>/dev/null | tr "\\n" " "; find /vendor/tinkerglass 2>/dev/null | wc -l; readlink /vendor/tinkerglass/current')[1].split()
    e.sh(f'rm -rf {STAGE}'); unpack(e, 'other' if what == 'update' else 'full'); r = commit(e); good = s and p == 'stock' and not f and r[0] == 0; bad += not good
    say(f'{what} state {k}: {"OK" if good else "PROBLEM"} menu={p} stock files ok={s} disks={f or "clean"} has={v} installing afterwards: {"works" if r[0] == 0 else r}'); e.power_cut()
say(f'{what} part {n}/{m}: {count} states, {bad} problems')
