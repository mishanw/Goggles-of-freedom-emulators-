"""Goggles Integra: start, names, buttons and menu, the pretend radio, the build number from settings, four battery pulls. usage: integra.py PICTURES_FOLDER"""
from common import *
import struct
pics = sys.argv[1]; os.makedirs(pics, exist_ok=True); w = f'{WORK}/integra'; shutil.rmtree(w, True); os.makedirs(w); bad = []
def check(what, ok, *more): say('ok  ' if ok else 'BAD ', what, *more); ok or bad.append(what)
q = lambda c: e.sh(c)[1].strip()
e = g3emu.Emu(w, window=True); e.on(); e.ready(120)
check('names', q('echo $(getprop ro.product.device) $(getprop ro.product.name) $(getprop ro.build.version.incremental) $(getprop ro.serialno)') == 'e3t_zv901 e3t_zv901 39158 EMULATOR-INTEGRA', q('grep zv901 /system/build.prop'))
names = q('cat /sys/class/input/event*/device/name').split('\n'); check('buttons as on the other 5D goggles, no touchpad', 'omc_keys' in names and 'cyttsp5_mt' not in names, names)
check('no SELinux address is claimed', q('od -An -tx4 -N4 -j 19695028 /dev/mem') == '00000000')
time.sleep(3); e.shot(f'{pics}/menu.png'); e.key('RIGHT'); time.sleep(1); e.shot(f'{pics}/menu-status.png')
e.key('BACK', 'DOWN', 'DOWN', 'DOWN', 'RIGHT', 'DOWN', 'DOWN', 'DOWN', 'DOWN', 'OK'); time.sleep(1.5); e.shot(f'{pics}/about.png')
e.key('BACK', 'BACK', 'BACK'); time.sleep(1); e.shot(f'{pics}/home.png'); a = digest(f'{pics}/home.png'); e.key('DOWN'); time.sleep(1); e.shot(f'{pics}/shortcuts.png'); e.key('BACK'); time.sleep(.5); e.key('OK'); time.sleep(1); e.shot(f'{pics}/ok-opens-menu.png')
check('home, shortcuts and menu look different', len({digest(f'{pics}/{n}.png') for n in ('home', 'shortcuts', 'ok-opens-menu')}) == 3)
q('for i in 0 3; do timeout 14 cat /dev/input/event$i > /tmp/ev$i & done'); e.wait('[ $(ls -l /proc/[0-9]*/fd 2>/dev/null | grep -c "/tmp/ev[03]") -ge 2 ]', 8, .2); time.sleep(.5); e.key('UP', 'DOWN', 'LEFT', 'RIGHT', 'OK', 'BACK'); time.sleep(12)
def codes(i): b = bytes.fromhex(''.join(q(f'od -An -v -tx1 /tmp/ev{i}').split())); return [c for t, c, v in (struct.unpack_from('<HHi', b, n + 16) for n in range(0, len(b) - 23, 24)) if t == 1 and v == 1]
check('codes of the 5D button and BACK', codes(3) == [108, 103, 106, 105] and codes(0) == [28, 158], codes(3), codes(0))
check('radio on USB (2ca3:5002)', e.wait('grep -l 5002 /sys/bus/usb/devices/*/idProduct', 60), q('radio')[:300].replace('\n', ' | '))
q('echo 0 > /sys/class/gpio/gpio0/value'); check('radio goes away while its reset is held', e.wait('! grep -l 5002 /sys/bus/usb/devices/*/idProduct', 30)); q('echo 1 > /sys/class/gpio/gpio0/value')
check('and comes back', e.wait('grep -l 5002 /sys/bus/usb/devices/*/idProduct', 90), q('radio')[:160].replace('\n', ' | '))
for n, t in enumerate((2, 6, 11, 17)):
    e.power_cut(); e.on(); time.sleep(t); e.p.kill(); e.p.wait()
e.power_cut(); f = fsck(w); e = on(w, append='g3.build=10.00.99.12', window=True); check('starts after four battery pulls during start-up, disks clean', not f, f)
check('menu is up', e.wait('pidof dji_glasses', 30)); check('files the start depends on are whole', stock_files(e))
check('build number from settings', q('getprop ro.dji.build.version; grep -c 10.00.99.12 /system/build.prop; getprop ro.serialno').split() == ['10.00.99.12', '1', 'EMULATOR-INTEGRA'])
e.power_cut(); say('FAILED: ' + ', '.join(bad) if bad else 'all passed'); sys.exit(bool(bad))
