"""Computer tests of the Black Hole Recorder. python3 test_recorder.py SDK_DIR   (needs Linux and gcc; SDK_DIR: tinkerglass/device/sdk)
The lines have the format of the goggles' system log; the values are invented (made_up_data.py, g3_four_receivers_synthetic.csv, ../samples).
SPDX-License-Identifier: AGPL-3.0-or-later"""
import csv, fcntl, glob, os, random, shutil, signal, subprocess, sys, tempfile, time
here = os.path.dirname(os.path.abspath(__file__)); mod = here + '/../source'
sys.path[:0] = [here, here + '/../../log-format']; import tgbb, made_up_data
T = tempfile.mkdtemp(prefix='bh-'); TICK = 0.05
cc = ['gcc', '-std=c11', '-Wall', '-Wextra', '-Werror', '-O1', '-g', '-DBH_TICK_MS=50', '-DBH_FILES=4', '-DBH_FILE_MAX=60000', '-DBH_CARD_FREE=4000000']
san = ['-fsanitize=address,undefined', '-fno-sanitize-recover']
subprocess.run(cc + san + ['-o', T + '/recorder', mod + '/recorder.c', '-lpthread', '-lm'], check=True)
def sim(d): subprocess.run(cc + ['-I', mod, f'-DBH_SHARED="{d}/live"', '-o', d + '/sim', here + '/radio_sim.c'], check=True)
subprocess.run(cc + ['-I', sys.argv[1], '-fPIC', '-shared', '-o', T + '/entry.so', mod + '/entry.c', '-lpthread'], check=True)
subprocess.run(cc + ['-I', sys.argv[1], '-o', T + '/host', here + '/fake_host.c', '-ldl'], check=True)
def wait(f, what, s=8):
    end = time.time() + s
    while time.time() < end:
        r = f()
        if r: return r
        time.sleep(0.02)
    raise SystemExit('FAILED: ' + what)
def ok(c, what):
    if not c: raise SystemExit('FAILED: ' + what)
    print('ok  ', what)
def rows(p): return list(csv.DictReader(open(p)))
def latest(d):
    try: return {r['name']: r for r in rows(d + '/latest.csv')}
    except FileNotFoundError: return {}
def vals(p): return [(r['name'], r['value'], r['status']) for r in rows(p) if r['kind'] == 'metric']
S = '01-01 09:30:38.708  1202  1202 I DUSS7F  : '
def bat(c, g, i, t): return S + f'1,10,real_soc:{c},bat_on_charge:{g},full_capacity:2,batery_circle_time:0,current:{i},temperature:{t},bat_in_pos:0,authen_state:1,len:43\n'
def fan(d, t, r): return S + f'fan capture cnt[0:12]: period[3908870], cycle[1942890], duty[{d}], target[{t}], rps[{r // 60}], rpm[{r}]\n'
def volt(v): return S + f'[app_utils] handleGetBatteryInfoCb() line 71: IntegratedBatteryManager: get battery dynamic info: voltage[{v}mv], percent[79], temp[230]\n'
def grp(g, v): return S + f'          {g}_temperature_group, 0<-> {v},  60, 0, 0, 0\n'
JUNK = [S + 'something else serial_no:SECRET123 ssid[SECRETNET]\n', '01-01 05:56:26.219   949   949 I DUSS5A  : temperature_group: e3t_temperature_group\n',
        '01-01 09:20:55.083   949  1545 E DUSS5A  : parse_temperature: rf_temperature_group: init_chan_num: 5, chan_num: 2\n', S + 'x' * 5000 + ' real_soc:1\n', '\n', 'broken real_soc:3,bat_on_charge:1,current:1,temperature:9,\n']
def real_lines(path):
    """Log lines made from a recording"""
    m = [r for r in rows(path) if r['kind'] == 'metric']; out = []; i = 0
    tenth = lambda r: 0 if r['value'] == '' else round(float(r['value']) * 10)
    while i < len(m):
        n = m[i]['name']
        if n == 'battery_charge': out.append(bat(*[m[i + k]['value'] for k in range(3)], tenth(m[i + 3]))); i += 4
        elif n == 'fan_duty': out.append(fan(*[int(m[i + k]['value']) for k in range(3)])); i += 3
        elif n == 'battery_voltage': out.append(volt(m[i]['value'])); i += 1
        else: out.append(grp(n[4:-11], tenth(m[i]))); i += 1
    return out
def start(name, first=''):
    d = f'{T}/{name}'; os.makedirs(d + '/live'); os.makedirs(d + '/card'); open(d + '/system.log', 'w').write(first)
    p = subprocess.Popen([T + '/recorder', d + '/data', d + '/system.log', d + '/live', d + '/card'], stdin=subprocess.PIPE, stderr=subprocess.PIPE); wait(lambda: latest(d + '/live'), 'start')
    return d, p
def add(d, s):
    with open(d + '/system.log', 'a') as f: f.write(s)
def end(p, sig=None):
    p.send_signal(sig) if sig else p.stdin.close()
    ok(p.wait(5) == 0, 'ends cleanly on ' + ('SIGTERM' if sig else 'the end of its stream')); e = p.stderr.read().decode(); ok('ERROR' not in e and 'runtime' not in e, 'no memory error found'); return e
try:
    # 1. nothing old as new, stale, zero temperatures, meta
    d, p = start('a', bat(11, 0, 0, 111) + 'half a line real_soc')
    l = latest(d + '/live'); ok(all(l[n]['status'] == 'read_error' and l[n]['value'] == '' for n in ('battery_charge', 'fan_speed', 'dji_s2_group_temp')), 'lines from before the start are not used')
    p.stdin.write(b'd'); p.stdin.flush()
    add(d, ':3\n' + ''.join(JUNK) + bat(79, 1, 93, 230) + fan(49, 60, 7620) + volt(8122) + grp('e3t', 516) + grp('s2', 500) + grp('rf', 470) + grp('panel', 0))
    l = wait(lambda: (x := latest(d + '/live')).get('battery_charge', {}).get('value') == '79' and x, 'values arrive')
    want = dict(battery_charge='79', battery_charging='1', battery_current_raw='93', battery_temp='23.0', fan_duty='49', fan_target='60', fan_speed='7620', battery_voltage='8122', dji_e3t_group_temp='51.6', dji_s2_group_temp='50.0', dji_rf_group_temp='47.0')
    ok(all(l[k]['value'] == v and l[k]['status'] == 'ok' for k, v in want.items()), 'all twelve readings right, lines in the format of the log')
    ok(l['dji_panel_group_temp']['value'] == '' and l['dji_panel_group_temp']['status'] == 'read_error', 'a temperature of 0 counts as no reading')
    ok(not tgbb.check(d + '/live/latest.csv')[0], 'latest.csv passes the format check')
    wait(lambda: latest(d + '/live')['fan_speed']['status'] == 'stale', 'stale'); ok(latest(d + '/live')['battery_charge']['status'] == 'ok', 'old readings turn stale, each after its own time')
    ok(subprocess.run([T + '/recorder', d + '/data', d + '/system.log', d + '/live', d + '/card'], stdin=subprocess.DEVNULL, stderr=subprocess.DEVNULL).returncode == 1, 'a second recorder refuses to start')
    p.stdin.write(b'a'); p.stdin.flush(); time.sleep(.15); p.stdin.write(b'd'); p.stdin.flush(); time.sleep(.15); end(p)
    f = glob.glob(d + '/data/rec_*.csv')[0]; bad, meta, ev, names, _ = tgbb.check(f); ok(not bad and [e[1:] for e in ev] == [('start', 'start'), ('mod_start', 'analog'), ('mod_stop', 'analog'), ('stop', 'switched_off')], 'recording passes the format check, with Analog start and stop')
    ok('SECRET' not in open(f).read(), 'nothing else from the log is copied'); ok(not os.path.exists(d + '/live/latest.csv'), 'latest.csv is gone after the stop')
    # 2. a long made-up recording, in random pieces, with DJI starting new files
    src = T + '/made_up.csv'; made_up_data.write(src); lines = real_lines(src); text = ''.join(l + (random.choice(JUNK) if random.random() < .1 else '') for l in lines); d, p = start('b'); random.seed(7); i = n = 0
    while i < len(text):
        k = random.randint(1, 60000); add(d, text[i:i + k]); i += k; time.sleep(random.random() * .12)
        if n < 8 and random.random() < .3:
            if text[i - 1:i] != '\n':
                j = text.find('\n', i) + 1; add(d, text[i:j]); i = j
            os.rename(d + '/system.log', d + '/system.log.1'); open(d + '/system.log', 'w').close(); n += 1; time.sleep(.12)
    time.sleep(.3); end(p, signal.SIGTERM); files = sorted(glob.glob(d + '/data/rec_*.csv')); print('     ', len(lines), 'readings,', n, 'new log files,', len(files), 'recordings kept')
    ok(len(files) == 4 and not any(tgbb.check(f)[0] for f in files), 'size limit: new file each time, oldest removed, all pass the check')
    mt = [tgbb.check(f)[1]['session'] for f in files]; ev = [[e[1:] for e in tgbb.check(f)[2]] for f in files]
    ok(len(set(mt)) == 1 and all(e[-1] == ('stop', 'size_limit') for e in ev[:-1]) and all(e[0] == ('start', 'continued') for e in ev), 'files of one session share its session number and say that they go on')
    got = [v for f in files for v in vals(f)]; ref = vals(src); ok(len(got) > 3000 and got == ref[-len(got):], f'the {len(got)} values kept equal the ones put in, none lost or doubled')
    # 3. log emptied in place; log too fast; log missing at first
    d, p = start('c'); add(d, JUNK[0] + bat(50, 0, 0, 200)); wait(lambda: latest(d + '/live')['battery_charge']['value'] == '50', 'c1'); open(d + '/system.log', 'w').write(bat(51, 0, 0, 200)); ok(wait(lambda: latest(d + '/live')['battery_charge']['value'] == '51', 'emptied'), 'log emptied in place'); add(d, (S + 'y' * 100 + '\n') * 20000 + bat(52, 0, 0, 200)); wait(lambda: latest(d + '/live')['battery_charge']['value'] == '52', 'too fast')
    p.kill(); p.wait(); f = glob.glob(d + '/data/rec_*.csv'); print('ok   a flood of lines is skipped, the newest value still arrives')
    os.remove(d + '/system.log'); p = subprocess.Popen([T + '/recorder', d + '/data', d + '/system.log', d + '/live', d + '/card'], stdin=subprocess.PIPE, stderr=subprocess.PIPE); time.sleep(.2); add(d, bat(53, 0, 0, 200))
    wait(lambda: latest(d + '/live')['battery_charge']['value'] == '53', 'late log'); print('ok   starts again after being killed, and waits for a missing log'); end(p)
    # 5. strength of four antennas: ChatGPT's made-up file, through the same way a mod would use
    fx = here + '/g3_four_receivers_synthetic.csv'; SEL = {'left_fold+right_fold': 0, 'left_band+right_fold': 1, 'left_fold+right_band': 2, 'left_band+right_band': 3}
    def plan(path, src=fx, gain=lambda t: 40):
        t = {}; sel = None
        for q in rows(src):
            if q['name'] == 'rx_selection': sel = q['value']
            if q['name'].startswith('rx_') and q['kind'] == 'metric': t.setdefault(int(q['t_ms']), [SEL[sel], []])[1].append(q['value'])
        open(path, 'w').write(''.join(f'S {k} {a} {gain(k)} {" ".join(v)}\n' for k, (a, v) in t.items())); return t
    radio = lambda fs: [q for f in fs for q in rows(f) if q['kind'] == 'metric' and q['name'].startswith('rx_')]; events = lambda fs, *n: [(q['name'], q['value']) for f in fs for q in rows(f) if q['kind'] == 'event' and q['name'] in n]
    d, p = start('s'); sim(d); plan(d + '/plan', gain=lambda t: 40 if t < 12000 else 37); q = subprocess.Popen([d + '/sim', d + '/plan'], stdout=subprocess.PIPE, text=True)
    for i in range(18): add(d, volt(8000 + i)); time.sleep(1)
    l = latest(d + '/live'); ok(l['rx_left_band']['status'] == 'ok' and l['rx_left_fold']['status'] == 'stale' and int(l['rx_left_fold']['age_ms']) > 5000, 'latest.csv: six antennas, the two that are switched off are stale'); ok(not tgbb.check(d + '/live/latest.csv')[0], 'latest.csv still passes the format check')
    o = q.communicate()[0]; print('     ', o.split(chr(10))[0]); time.sleep(.2); end(p); f = sorted(glob.glob(d + '/data/rec_*.csv')); ok(len(f) > 1 and not any(tgbb.check(x)[0] for x in f), f'{len(f)} files, all pass the format check')
    g = radio(f); w = radio([fx]); ok([(x['name'], x['value']) for x in g] == [(x['name'], f"{float(x['value']):.2f}") for x in w] and len(g) == 1600, 'all 1,600 strengths came through, right antenna, right order')
    true = lambda x: int(x['t_ms']) - int(x['age_ms'] or 0); off = [true(a) - int(b['t_ms']) for a, b in zip(g, w)]; ok(max(off) - min(off) < 60, f'their times fit within {max(off) - min(off)} ms over 20 s')
    e = [b for a, b in events(f, 'rx_selection')]; ok([v for i, v in enumerate(e) if not i or e[i - 1] != v] == list(dict(sorted(SEL.items(), key=lambda x: [0, 2, 1, 3].index(x[1])))), 'antenna changes noted in order, and again in each new file'); ok(events(f, 'gap') == [] and ('rx_gain_db', '37') in events(f, 'rx_gain_db'), 'nothing missing, gain change noted')
    # 6. the recording's disk stands still: the live file must not
    d, p = start('h'); sim(d); plan(d + '/plan'); q = subprocess.Popen([d + '/sim', d + '/plan'], stdout=subprocess.PIPE, text=True); time.sleep(1); p.send_signal(signal.SIGUSR1); worst = 0; t0 = time.time()
    while time.time() < t0 + 5: worst = max(worst, time.clock_gettime(time.CLOCK_BOOTTIME) * 1000 - int(latest(d + '/live')['schema']['t_ms'])); time.sleep(.03)
    ok(worst < 400, f'recording stands still for 5 s: latest.csv goes on (at most {worst:.0f} ms old, normal here is 50)'); p.send_signal(signal.SIGUSR2); q.wait(); time.sleep(.2); end(p); f = sorted(glob.glob(d + '/data/rec_*.csv')); ok(len(radio(f)) == 1600 and not any(tgbb.check(x)[0] for x in f), 'and nothing is missing from the recording')
    d, p = start('i'); p.send_signal(signal.SIGUSR1); add(d, 'x\n'); [(add(d, ''.join(volt(7000 + i) for i in range(1000))), time.sleep(.15)) for k in range(7)]; add(d, volt(6999)); wait(lambda: latest(d + '/live')['battery_voltage']['value'] == '6999', 'live during overflow'); p.send_signal(signal.SIGUSR2); time.sleep(.5); add(d, volt(1)); time.sleep(.3); end(p)
    f = sorted(glob.glob(d + '/data/rec_*.csv')); n = sum(len(vals(x)) for x in f); lost = sum(int(v.split('_')[-1]) for a, v in events(f, 'gap')); ok(lost > 0 and n + lost == 7002 and not any(tgbb.check(x)[0] for x in f), f'too much for the queue: {n} kept, {lost} counted as lost, together all')
    # 7. looks at the raw signal
    LK = os.environ.get('LOOKS', here + '/../samples'); sn = sorted(glob.glob(LK + '/*.iqp')); ok(len(sn) >= 2, 'pretend looks are there'); order = [2, 1]      # snapshots.js: even ones left fold, right head; odd ones left head, right fold
    lp = lambda path, n, gap: open(path, 'a').write(''.join(f'L {i * gap} {order[i % 2]} {sn[i % 2]}\n' for i in range(n))); lk = lambda d: sorted(glob.glob(d + '/card/BlackHole/*/look_*.json'))
    d, p = start('l'); sim(d); plan(d + '/plan'); lp(d + '/plan', 40, 500); time.sleep(.5); ok(not os.path.exists(d + '/live/looks.sock'), 'looks are off until asked for'); p.stdin.write(b'L'); p.stdin.flush(); wait(lambda: os.path.exists(d + '/live/looks.sock'), 'looks wanted')
    o = subprocess.run([d + '/sim', d + '/plan'], capture_output=True, text=True).stdout; print('     ', o.strip().replace(chr(10), ' | ')); wait(lambda: len(lk(d)) == 40, 'looks saved'); time.sleep(.2); end(p); f = sorted(glob.glob(d + '/data/rec_*.csv'))
    import json; J = [json.load(open(x)) for x in lk(d)]; same = [open(x[:-4] + 'iqp', 'rb').read() == open(sn[i % 2], 'rb').read() for i, x in enumerate(lk(d))]; ok(all(same), '40 looks of 3.7 MB, twice a second: every byte right')
    ref = [json.load(open(x[:-3] + 'json')) for x in sn[:2]]; ok(all(j['antennas'] == ref[i % 2]['antennas'] and j['sample_rate'] == 15360000 and j['centre_hz'] == 5732000000 for i, j in enumerate(J)), 'each names its four antennas as the analyzer wants them'); ok(len({j['session'] for j in J} | {tgbb.check(x)[1]['session'] for x in f}) == 1 and len(radio(f)) == 1600 and events(f, 'gap') == [], 'same session number as the recording, which misses nothing meanwhile')
    # the card: too many at once, full, gone, back; and wrong looks
    if os.geteuid() == 0:
        d, p = start('m'); sim(d); mt = lambda size: subprocess.run(['mount', '-t', 'tmpfs', '-o', f'size={size}', 'none', d + '/card'], check=True); um = lambda: subprocess.run(['umount', '-l', d + '/card'], check=True)
        try:
            mt('30m'); p.stdin.write(b'L'); p.stdin.flush(); wait(lambda: os.path.exists(d + '/live/looks.sock'), 'm1'); open(d + '/plan', 'w').close(); lp(d + '/plan', 12, 200); subprocess.run([d + '/sim', d + '/plan'], capture_output=True); time.sleep(.5); n = len(lk(d)); fr = os.statvfs(d + '/card'); ok(n in (6, 7) and fr.f_bavail * fr.f_frsize > 3e6 and len(glob.glob(d + '/card/BlackHole/*/*.iqp')) == n, f'card full: stops after {n} looks, leaves the room it must, no half file')
            ok(not os.path.exists(d + '/live/looks.sock') and p.poll() is None, 'mods see that no look is wanted, the recorder goes on'); um(); mt('100m'); wait(lambda: os.path.exists(d + '/live/looks.sock'), 'm2'); print('ok   an empty card in its place: goes on by itself')
            open(d + '/plan', 'w').close(); lp(d + '/plan', 12, 20); p.send_signal(signal.SIGUSR1); subprocess.run([d + '/sim', d + '/plan'], capture_output=True); time.sleep(.3); p.send_signal(signal.SIGUSR2); time.sleep(2); k = len(lk(d)); p.stdin.write(b'l'); p.stdin.flush(); wait(lambda: not os.path.exists(d + '/live/looks.sock'), 'off'); time.sleep(.2)
            f = sorted(glob.glob(d + '/data/rec_*.csv')); time.sleep(.6); end(p); lost = sum(int(v.split('_')[-1]) for a, v in events(f, 'gap')); ok(k == 6 and k + lost == 13, f'12 looks while the card stands still, and the one for which the full card had no room: {k} saved, {lost} counted as lost'); print('     ', events(f, 'looks_start', 'looks_stop', 'gap'))
        finally: um()
    d, p = start('n'); p.stdin.write(b'L'); p.stdin.flush(); wait(lambda: os.path.exists(d + '/live/looks.sock'), 'n'); import socket, struct; c = socket.socket(socket.AF_UNIX, socket.SOCK_DGRAM); now = int(time.clock_gettime(time.CLOCK_BOOTTIME) * 1000)
    for a in ('in', 'looks'):
        for m in (b'', b'x', os.urandom(48), os.urandom(56), os.urandom(3000)): c.sendto(m, f'{d}/live/{a}.sock')
    L = lambda mod=b'x', sel=0, n=1000, t=now: struct.pack('<IIq12shBBQIIQ', 0x314c4842, 0, t, mod, 40, sel, 0, 5732 * 10**6, 15360000, n, 0); fd = os.open(sn[0], os.O_RDONLY); pi = os.pipe(); s_ = lambda m, *fds: c.sendmsg([m], [(socket.SOL_SOCKET, socket.SCM_RIGHTS, struct.pack(f'{len(fds)}i', *fds))], 0, f'{d}/live/looks.sock')
    for m, a in ((L(), pi[:1]), (L(b'../../x'), [fd]), (L(sel=9), [fd]), (L(n=2**31), [fd]), (L(n=0), [fd]), (L(t=now + 10**6), [fd]), (L(t=5), [fd]), (L(), [pi[0], fd])): s_(m, *a)
    c.sendto(struct.pack('<IIq12shBB4f', 0x31534842, 7, now, b'a,b\n', 0, 0, 0, 1, 2, 3, 4), f'{d}/live/in.sock'); c.sendto(struct.pack('<IIq12shBB4f', 0x31534842, 9, now, b'good', -32768, 255, 0, 1, float('nan'), float('inf'), 1e30), f'{d}/live/in.sock'); time.sleep(.4)
    l = latest(d + '/live'); ok(l['rx_middle_0']['value'] == '1.00' and l['rx_middle_1']['status'] == l['rx_left']['status'] == l['rx_right']['status'] == 'read_error' and 'rx_left_fold' not in l, 'nonsense is refused; an unknown switch position is not guessed'); n = len(os.listdir(f'/proc/{p.pid}/fd')); ok(n < 14 and not lk(d), f'no file kept open ({n}), no look written'); end(p); f = glob.glob(d + '/data/rec_*.csv'); ok(not tgbb.check(f[0])[0], 'recording passes the format check')
    # 4. the start piece
    r = T + '/root'; [os.makedirs(f'{r}/{x}') for x in ('run/black_hole', 'data/analog', 'run/open_ofdm', 'run/fpvos', 'files/black_hole/bin')]
    # Analog's lock is where Tinkerglass's own header says (0.1.0 looked in the run folder)
    ok('#define TG_PATH_ANALOG_DIR "/data/tinkerglass/data/analog"' in open(sys.argv[1] + '/tg_contract.h').read(), "Analog's folder is where this test puts its lock")
    # the real program takes the goggles' paths; here a small script gives it the test's paths
    open(r + '/system.log', 'w').close(); os.mkdir(r + '/live'); b = r + '/files/black_hole/bin/recorder'
    open(b, 'w').write(f'#!/bin/sh\necho x >>{r}/starts\nexec {T}/recorder "$1" {r}/system.log {r}/live {r}/card\n'); os.chmod(b, 0o755)
    conf = lambda **k: open(r + '/conf', 'w').write(''.join(f'{a}={v}\n' for a, v in k.items()))
    out = open(T + '/host.log', 'w'); conf(record='Off', with_dji=1, with_analog=1, looks=0); os.mkdir(r + '/card'); h = subprocess.Popen([T + '/host', r, T + '/entry.so'], stdin=subprocess.PIPE, stdout=out)
    def change(**k): conf(**k); h.stdin.write(b'x'); h.stdin.flush()
    runs = lambda: latest(r + '/live').get('running', {}).get('value'); starts = lambda: len(open(r + '/starts').readlines()) if os.path.exists(r + '/starts') else 0
    lk = open(r + '/data/analog/service.lock', 'w'); an = lambda on: fcntl.flock(lk, fcntl.LOCK_EX if on else fcntl.LOCK_UN)
    time.sleep(.4); ok(starts() == 0, 'Off: never starts'); change(record='With everything', with_dji=0, with_analog=0); wait(lambda: runs() == 'dji', 'all'); an(1); wait(lambda: runs() == 'analog', 'all+analog'); ok(starts() == 1, 'With everything: keeps running when Analog starts'); ok(not os.path.exists(r + '/live/looks.sock'), 'looks: off as set'); change(record='With everything', with_dji=0, with_analog=0, looks=1); wait(lambda: os.path.exists(r + '/live/looks.sock'), 'looks on'); change(record='With everything', with_dji=0, with_analog=0, looks=0); wait(lambda: not os.path.exists(r + '/live/looks.sock'), 'looks off'); ok(starts() == 1, 'looks can be switched while it runs')
    change(record='Only what I pick', with_dji=1, with_analog=0); wait(lambda: not runs(), 'pick dji'); an(0); wait(lambda: runs() == 'dji', 'dji again'); print('ok   Pick, DJI only: stops when Analog starts, starts again after it')
    change(record='Only what I pick', with_dji=0, with_analog=1); wait(lambda: not runs(), 'pick analog'); time.sleep(.2); ok(not runs(), 'Pick, Analog only: not with DJI video'); an(1); wait(lambda: runs() == 'analog', 'analog'); print('ok   Pick, Analog only: starts with Analog')
    an(0); wait(lambda: not runs(), 'stop'); open(r + '/run/fpvos/radio', 'w').close(); change(record='Only what I pick', with_dji=1, with_analog=1); time.sleep(.3); ok(not runs(), 'fpvOS is not mistaken for DJI video'); os.remove(r + '/run/fpvos/radio'); wait(lambda: runs() == 'dji', 'x')
    pid = lambda: subprocess.run(['pgrep', '-f', T + '/recorder ' + r], capture_output=True, text=True).stdout.split(); s = starts(); os.kill(int(pid()[0]), signal.SIGTERM); time.sleep(.3); ok(not pid(), 'stopped from outside: does not come back at once'); wait(lambda: runs() == 'dji', 'back'); ok(starts() == s + 1, 'and is started again later')
    h.kill(); h.wait(); wait(lambda: not pid(), 'orphan'); ok(all(not tgbb.check(f)[0] for f in glob.glob(r + '/data/black_hole/rec_*.csv')), 'menu program killed: the recorder ends too, and its files pass the check')
    open(b, 'w').write(f'#!/bin/sh\necho x >>{r}/starts\nexit 1\n'); s = starts(); h = subprocess.Popen([T + '/host', r, T + '/entry.so'], stdin=subprocess.PIPE, stdout=out); time.sleep(3); ok(starts() - s == 3, 'a recorder that keeps failing is given up after three tries'); h.kill()
    print('all ok')
finally: shutil.rmtree(T, ignore_errors=True)
