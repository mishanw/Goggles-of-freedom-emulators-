"""Black Hole Recorder, 'Only what I pick', with the real Analog program. usage: emulator_pick.py <folder>"""
import os, sys
from common import *
RUN = '/data/tinkerglass/run'; L = '/tmp/black-hole/latest.csv'; bad = 0
def want(what, ok):
    global bad; bad += not ok; say('OK     ' if ok else 'PROBLEM', what)
def conf(e, d, a): e.sh(f'printf "record=Only what I pick\\nwith_dji={d}\\nwith_analog={a}\\n" > /data/tinkerglass/config/black_hole.conf', check=True)
def analog(e): e.sh(f'mkdir -p {RUN}/menu; echo analog.0 > {RUN}/menu/.l; mv {RUN}/menu/.l {RUN}/menu/launch-test-1-1')
b = installed('pick', sys.argv[1], 'full', {'black_hole': 'record=Off'}); w = f'{WORK}/pick'; copy_disks(b, w); e = on(w)
e.wait('pidof dji_glasses', 60, 1); time.sleep(20); want('Off: not running', e.sh('pidof recorder')[0] != 0)
conf(e, 1, 0); want('DJI only: starts with DJI video, changed while on', e.wait(f'grep -q running,dji, {L}', 15))
analog(e); want('DJI only: ends when Analog starts', e.wait('pidof analog_view', 30) and e.wait('! pidof recorder', 15))
conf(e, 0, 1); want('Analog only: starts during Analog', e.wait(f'grep -q running,analog, {L}', 15))
e.sh('kill $(pidof channels) $(pidof analog_view)'); want('Analog only: ends with Analog', e.wait('! pidof recorder', 40))
say('problems:', bad); e.power_cut()
