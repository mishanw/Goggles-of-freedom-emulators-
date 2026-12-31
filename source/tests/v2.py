"""FPV Goggles V2 with Tinker V2's zip, unchanged: tests/v2.py ZIP [flow] [cuts] [refuse]     cuts=1 is only the battery pulled after 1 second"""
import os, shutil, sys, tempfile, time
sys.path.insert(0, os.path.join(os.path.dirname(os.path.abspath(__file__)), '..')); import g3emu
Z = sys.argv[1]; want = sys.argv[2:] or ['flow', 'cuts', 'refuse']; bad = []
def ok(n, c, more=''):
    print('ok  ' if c else 'FAIL', n, more if not c else '', flush=True); c or bad.append(n)
def new(**k): w = tempfile.mkdtemp(prefix='v2t'); e = g3emu.Emu(w, **k); e.on().ready(200); return e
def end(e): e.power_cut(); shutil.rmtree(e.w, True)
def menu(e, t=40): return e.wait('[ "$(getprop dji.glasses_wm150_service)" = 1 ] && pidof dji_gls_wm150_original >/dev/null', t)
def start(e, entry='UP'): menu(e); time.sleep(2); e.key('OK', entry, 'OK'); return e.wait('[ -s /tmp/tinker_v2.hb ] && grep -q "DISPLAY READY" /tmp/tinker_v2.log', 60)
def normal(e): return menu(e) and e.wait('! pidof tinker_v2 && ! lsmod | grep -q sdrring && [ ! -e /tmp/tinker_v2.lock ]', 20)
def back(e): e.key('BACK', gap=.2); e.key('BACK')
def flow():
    e = new(); ok('installs', g3emu.install_v2(e, [Z])); ok('the menu comes back', menu(e)); ok('starts from the menu', start(e))
    ok('DJI menu is off meanwhile', e.sh('getprop dji.glasses_wm150_service')[1].strip() == '0'); time.sleep(2); e.key('BACK'); time.sleep(1); back(e); ok('BACK twice leaves, goggles as before', normal(e)); ok('the radio is told to stop', 'back to normal' in e.console())
    start(e); e.sh('kill -9 $(pidof tinker_v2)'); ok('program killed: goggles come back', normal(e))
    start(e); e.sh('kill -STOP $(pidof tinker_v2)'); ok('program hangs: its watchdog brings the goggles back', menu(e, 60) and normal(e))
    start(e); e.sh('kill -9 $(cat /tmp/tinker_v2.lock)'); time.sleep(1); e.key('BACK'); time.sleep(1); back(e); ok('launcher killed, then left: goggles come back', menu(e, 60) and e.wait('! pidof tinker_v2', 10))
    ok('installs again over itself', g3emu.install_v2(e, [Z])); r = e.sh('sh /opt/tinker-v2/uninstall.sh', 90); ok('uninstalls', r[0] == 0 and 'TV2_OK' in r[1], r[1]); ok('the menu is there without it', menu(e) and e.sh('grep tinker /system/gui/xml/racing_top_menu.xml')[0]); ok('nothing left', not e.sh('/opt/bin/busybox find /opt/ -name "*tinker*"')[1].strip())
    m = [l for l in e.console().splitlines() if 'MISUSE' in l]; ok('no misuse of the screen library', not m, m[:3]); end(e)
def cuts(only=''):
    for t in [float(only)] if only else (.3, 1, 2, 5):                                 # battery pulled so many seconds after the copying began
        e = new(); import threading
        def run():
            try: g3emu.install_v2(e, [Z])
            except Exception: pass
        h = threading.Thread(target=run, daemon=True); h.start(); e.wait('[ -e /tmp/tv2i/install.sh ]', 60, .05) if t < 1 else e.wait('[ -e /opt/tinker-v2.new ] || [ -e /opt/tinker-v2 ]', 60, .05); time.sleep(t); e.power_cut(); h.join(5); e.on().ready(200); ok(f'battery pulled during the installation ({t} s): starts into the menu', menu(e)); 
        if t == 2: ok('and installs after that', g3emu.install_v2(e, [Z]) and menu(e)); ok('starts', start(e)); e.power_cut(); e.on().ready(200); ok('battery pulled while watching: starts into the menu', menu(e))
        end(e)
def refuse():
    for a, say in (('g3.fw=other', 'other goggles firmware'), ('g3.radio=other', 'unknown radio firmware')):
        e = new(append=a); ok(f'{a}: refused', not g3emu.install_v2(e, [Z])); ok('  and nothing was changed', not e.sh('/opt/bin/busybox find /opt/ -name "*tinker*"')[1].strip()); end(e)
    e = new(append='g3.radio=1070'); ok('radio firmware of 01.07: installs', g3emu.install_v2(e, [Z])); end(e)
    e = new(append='g3.mode=fpv'); ok('FPV Drone mode: installs', g3emu.install_v2(e, [Z])); r = e.sh('/opt/tinker-v2/tinker-v2.sh'); ok('FPV Drone mode: does not start', r[0] == 1 and 'DIY mode' in r[1], r[1]); end(e)
for w in want: n, _, a = w.partition('='); globals()[n](*[a] * bool(a))
print('all passed' if not bad else f'{len(bad)} failed: {bad}'); sys.exit(bool(bad))
