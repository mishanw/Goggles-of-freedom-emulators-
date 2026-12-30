"""Pull the battery in the middle of installing, updating, removing or starting, at many moments; then switch on and look.
usage: powercut.py install|update|remove|start <folder with the install files> <seconds after the beginning> ..."""
from common import *
what, folder, times = sys.argv[1], sys.argv[2], sys.argv[3:]; w0 = f'{WORK}/cut-{what}-0'; w = f'{WORK}/cut-{what}'; bad = 0
if what == 'install':
    shutil.rmtree(w0, True); os.makedirs(w0); e = g3emu.Emu(w0); e.set_inbox(folder); e.on(); e.ready(90); unpack(e); e.off()
else:
    os.path.exists(w0) and shutil.rmtree(w0); shutil.copytree(installed('cut-' + what, folder, 'full'), w0)
    if what == 'update': e = on(w0, append='g3.noboot'); unpack(e, 'other'); e.off()
sysd = digest(f'{w0}/system.img')
for t in times:
    copy_disks(w0, w); e = on(w, append='' if what == 'start' else 'g3.noboot')
    part = ''
    if what == 'start':
        while e.uptime() < float(t): time.sleep(.1)
    else:
        c = f'{STAGE}/files/bin/tgd commit {STAGE}' if what != 'remove' else f'{T} uninstall'
        # no waiting for an answer: the command is sent, and `t` seconds later the machine is gone
        e.sh('true'); e.c.sendall(f'60 {c}; echo finished > /dev/kmsg\n'.encode()); time.sleep(float(t))
    e.p.kill(); e.p.wait(); part = f', {"" if "finished" in e.console() else "not "}finished' if what != 'start' else ''; e.power_cut(); f = fsck(w)
    try:
        e = on(w); up = True
    except RuntimeError as x: say(f'{what} cut at {t}: DOES NOT START: {str(x)[:200]}'); bad += 1; continue
    m = 'none'; note = ''
    if what in ('start', 'update'):
        ok = e.wait(f'{T} status | grep -q ", healthy,"', 100, 2) ; m = menu(e); good = m == 'mods' or (what == 'start' and m == 'stock')      # stock: cut between DJI taking the saved command and Tinkerglass putting it back
        note = '' if m == 'mods' else f' (mods did not start: trigger there={field(e, "boot_trigger")}, armed={field(e, "armed")}, last={field(e, "last_boot")[:60]})'
    else: time.sleep(max(0, 16 - e.uptime())); m = settled(e, 'stock', 60); good = m in ('stock', 'mods')
    v = e.sh('ls /vendor/tinkerglass 2>/dev/null | tr "\\n" " "; readlink /vendor/tinkerglass/current')[1].split(); s = stock_files(e)
    again = ''
    if what in ('install', 'update'):
        e.sh(f'rm -rf {STAGE}'); unpack(e, 'full' if what == 'install' else 'other'); r = commit(e); again = f' installing again: {"works" if r[0] == 0 else r}'; good &= r[0] == 0
    if what == 'remove':
        r = e.sh(f'test ! -e {T} || {T} uninstall; ls /vendor/tinkerglass'); again = f' removing again: {r[1].strip()[-90:]}'
    good &= s and not f; bad += not good
    say(f'{what} cut at {t} {part}: {"OK" if good else "PROBLEM"} menu={m}{note} stock files ok={s} disks={f or "clean"} has={v}{again} system same={sysd == digest(w + "/system.img")}'); e.power_cut()
say(f'{what}: {len(times)} cuts, {bad} problems')
