"""Mods that behave and mods that don't, over real restarts. usage: start.py good|init|fail|hang|later <folder with the install files> """
from common import *
mode, folder = sys.argv[1], sys.argv[2]; w = f'{WORK}/start-{mode}'
b = installed(mode, folder, 'full' if mode == 'good' else 'crash', {} if mode == 'good' else {'crashtest': 'mode=' + mode}); copy_disks(b, w); sysd = digest(f'{w}/system.img')
for n in range(1, 5 if mode != 'good' else 3):
    e = on(w, append=''); 
    if mode == 'good':
        ok = e.wait(f'{T} status | grep -q ", healthy,"', 100, 2); say(f'start {n}: healthy={ok} menu={menu(e)} attempts={field(e, "attempts")}'); e.power_cut(); continue
    end = time.time() + 150                              # until the start-up attempt has ended (or none came)
    while time.time() < end and 'service tinkerglass_boot ended' not in e.console(): time.sleep(1)
    time.sleep(3)
    say(f'start {n}: menu={settled(e, "stock", 40)} attempts="{field(e, "attempts")}" armed="{field(e, "armed")}" crash="{field(e, "last_crash")[:140]}" last="{field(e, "last_boot")[:120]}" vendor files ok={stock_files(e)}')
    e.power_cut()                                        # the hard way out every time
if mode == 'good':
    e = g3emu.Emu(w); e.inbox = f'{w}/inbox.img'; e.on(); t = time.time(); e.ready(90)
    while e.uptime() < 32: e.key('BACK', hold=.6, gap=.1)
    say(f'BACK held at power-on: menu={menu(e)} last_boot="{field(e, "last_boot")}"'); e.power_cut()
say('disks after it all:', fsck(w) or 'clean', '| system partition unchanged:', sysd == digest(f'{w}/system.img'))
