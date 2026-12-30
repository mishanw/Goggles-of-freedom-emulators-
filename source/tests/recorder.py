"""The Black Hole Recorder on the pretend goggles: does it start, follow the radio, survive what happens, and end? usage: recorder.py <folder>"""
from common import *
R = '/data/tinkerglass/data/black_hole'; RUN = '/data/tinkerglass/run'; L = '/tmp/black-hole/latest.csv'
b = installed('rec', sys.argv[1], 'full', {'black_hole': 'record=With everything'}); w = f'{WORK}/rec'; copy_disks(b, w); e = on(w); bad = 0
def want(what, ok, more=''):
    global bad; bad += not ok; say('OK     ' if ok else 'PROBLEM', what, more)
age = "echo $(( $(cut -d. -f1 /proc/uptime) - $(sed -n 2p %s | cut -d, -f1) / 1000 ))" % L
def fresh(): r = e.sh(age)[1].strip(); return r.lstrip('-').isdigit() and int(r) <= 3
def mod(m, limit=15): return e.wait(f'grep -q "meta,running,{m}," {L}', limit)
want('starts by itself after power-on', e.wait(f'test -s {L}', 90, 1), f'{e.uptime():.0f} s after power-on'); time.sleep(8)
want('latest values are fresh', fresh()); n = e.sh(f'grep -c ",metric," {L}')[1].strip(); want('all 12 readings are there', n == '12', n)
e.sh(f'mkdir -p {RUN}/menu; echo analog.0 > {RUN}/menu/.launch-test-1-1; mv {RUN}/menu/.launch-test-1-1 {RUN}/menu/launch-test-1-1')     # the real Analog program, searching a radio that is not there
want('notices that Analog has the radio', mod('analog', 30)); e.sh('kill $(pidof channels) $(pidof analog_view)'); want('notices that it gave it back', mod('dji', 40))
e.sh('kill -HUP $(pidof g3syslog)'); time.sleep(6); want('goes on after DJI turns over its log', fresh() and e.sh(f'cat {L}')[1].count(',ok,dji_system_log,') == 12)
p = e.sh('pidof recorder')[1].strip(); e.sh(f'kill -9 $(pidof dji_glasses)'); want('ends with the menu program', e.wait(f'test ! -d /proc/{p}', 10), f'pid {p}')
want('comes back with it', e.wait('pidof recorder', 60, 1) and e.wait(f'[ $({age[5:]}) -le 3 ]', 20) or fresh(), e.sh('pidof recorder')[1].strip()); time.sleep(9); n = e.sh(f'grep -c ",metric,.*,ok," {L}')[1].strip(); want('and has the readings again', n == '12', n)
e.sh(f'{T} stop', 40); want('ends when Tinkerglass is stopped', e.wait('! pidof recorder', 15)); want('stock menu is back', settled(e, 'stock', 30) == 'stock')
e.sh('sync'); os.makedirs(f'{w}/rec', exist_ok=True); c = os.path.join(os.path.dirname(g3emu.__file__), 'tools', 'tgbb.py')
for f in e.sh(f'ls {R}/*.csv')[1].split():
    t = e.sh(f'cat {f}')[1]; q = f'{w}/rec/{os.path.basename(f)}'; open(q, 'w').write(t)
    r = subprocess.run([sys.executable, '-I', c, 'check', q], capture_output=True, text=True).stdout if os.path.exists(c) else 'checker not found'; want(f'recording {os.path.basename(f)} passes the format check', 'problems none' in r, r.replace('\n', ' | ')[:420])
print(e.sh(f'cat {RUN}/black_hole/recorder.log; {T} log -n 300 | grep black_hole')[1]); say('problems:', bad); e.power_cut()
