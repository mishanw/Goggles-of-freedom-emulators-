"""Opens the menus of the mods as a tap would, takes pictures, and lets Analog try a radio that is not there. usage: menus.py <folder> <pictures folder>"""
from common import *
pics = sys.argv[2]; os.makedirs(pics, exist_ok=True); RUN = '/data/tinkerglass/run'
b = installed('menus', sys.argv[1], 'full'); w = f'{WORK}/menus'; copy_disks(b, w); e = on(w); say('healthy:', e.wait(f'{T} status | grep -q ", healthy,"', 100, 2))
def tap(entry): e.sh(f'mkdir -p {RUN}/menu; echo "{entry}" > {RUN}/menu/.launch-test-1-1 && mv {RUN}/menu/.launch-test-1-1 {RUN}/menu/launch-test-1-1'); 
for entry in ('core.settings.0', 'freedom.0', 'analog.0'):
    tap(entry); time.sleep(9); e.shot(f'{pics}/{entry}.png'); say(entry, e.sh('ps -A -o NAME | grep -E "settings|freedom|channels|analog"')[1].split())
    if entry == 'analog.0': e.key('OK'); time.sleep(12); e.shot(f'{pics}/analog-after-ok.png'); say('after OK', e.sh('ps -A -o NAME | grep -E "channels|analog"; tail -5 /data/tinkerglass/run/analog/*.log /data/tinkerglass/run/analog/status')[1])
    e.key('BACK', 'BACK', 'BACK'); time.sleep(4); say('closed:', e.sh('ps -A -o NAME | grep -E "settings|freedom|channels|analog"')[1].split(), 'menu', menu(e))
say(e.sh(f'{T} log -n 60 | tail -30; getprop | grep -i sdrs')[1]); e.power_cut()
