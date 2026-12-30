# SPDX-License-Identifier: MIT
"""Black Hole Recorder, format tgbb-0.2: one reader/checker and one importer. Python 3, no extra packages.
  python3 tgbb.py check FILE.csv              check a black box file and print a summary
  python3 tgbb.py from-health health.csv OUT  convert OpenOFDM's health.csv (one output file per power-on)
  python3 tgbb.py from-system OUT.csv system.log.5 system.log.4 ... system.log
                                              convert DJI's Goggles 3 system logs, OLDEST FILE FIRST (one output per stretch)
Only the fields listed here are copied, never whole lines. health.csv columns come from OpenOFDM's src/batlog.c; not yet tried
on a real one. DJI writes 0 in a temperature group when it has no
reading; that becomes read_error with no value."""
import csv, sys, os, re, uuid
from collections import deque
from datetime import datetime
COLS = ['t_ms', 'kind', 'name', 'value', 'unit', 'status', 'source', 'age_ms']
KINDS = {'meta', 'event', 'metric'}
STATUS = {'ok', 'stale', 'read_error', 'unsupported', 'freshness_unknown'}
NEED = ['schema', 'session', 'model', 'firmware', 'recorder']
# health.csv column: (our name, unit, does the value come from DJI's log without a time of its own?)
HEALTH = {'soc_pct': ('battery_charge', '%', 1), 'charging': ('battery_charging', 'bool', 1), 'batt_mv': ('battery_voltage', 'mV', 1),
 'batt_current': ('battery_current_raw', 'raw', 1), 'batt_temp_c': ('battery_temp', 'degC', 1), 'fan_rpm': ('fan_speed', 'rpm', 1),
 'fan_duty': ('fan_duty', '%', 1), 'fan_target': ('fan_target', '%', 1), 'temp_e3t_c': ('dji_e3t_group_temp', 'degC', 1),
 'temp_s2_c': ('dji_s2_group_temp', 'degC', 1), 'temp_rf_c': ('dji_rf_group_temp', 'degC', 1), 'temp_panel_c': ('dji_panel_group_temp', 'degC', 1),
 'cpu_pct': ('cpu_busy', '%', 0), 'load1': ('load_1min', 'count', 0), 'mem_avail_mb': ('mem_available', 'MiB', 0)}

# DJI's system log: what to find, then (our name, unit, divide by)
STAMP = re.compile(r'(\d\d-\d\d \d\d:\d\d:\d\d\.\d{3})\s')
SYSTEM = [(re.compile(r'\breal_soc:(\d+),bat_on_charge:(\d+),.*?\bcurrent:(-?\d+),temperature:(-?\d+),'),
           [('battery_charge', '%', 1), ('battery_charging', 'bool', 1), ('battery_current_raw', 'raw', 1), ('battery_temp', 'degC', 10)]),
          (re.compile(r'fan capture cnt\[.*?duty\[(\d+)\], target\[(\d+)\], rps\[\d+\], rpm\[(\d+)\]'),
           [('fan_duty', '%', 1), ('fan_target', '%', 1), ('fan_speed', 'rpm', 1)]),
          (re.compile(r'get battery dynamic info: voltage\[(\d+)mv\]'), [('battery_voltage', 'mV', 1)])]
SYSTEM += [(re.compile(r'\b%s_temperature_group, \d+<->\s*(-?\d+),' % g), [('dji_%s_group_temp' % g, 'degC', 10)]) for g in ('e3t', 's2', 'rf', 'panel')]
GAP_MS, BACK_MS = 10000, 1000                                 # a longer gap, or a clock that goes back by more: a new stretch

def check(path):
    """Returns (problems, meta, events, metric names, notes). Notes are normal for a file that is still being written."""
    raw = open(path, 'rb').read(); bad, notes = [], []
    if raw and not raw.endswith(b'\n'):
        raw = raw[:raw.rfind(b'\n') + 1]; notes.append('last line unfinished, dropped')
    rows = list(csv.reader(raw.decode('utf-8').splitlines()))
    if not rows or rows[0] != COLS: return ['wrong or missing header'], {}, [], {}, notes
    meta, events, names, last = {}, [], {}, -1
    for n, r in enumerate(rows[1:], 2):
        if len(r) != len(COLS): bad.append(f'line {n}: {len(r)} columns'); continue
        d = dict(zip(COLS, r))
        if not d['t_ms'].isdigit(): bad.append(f'line {n}: bad time'); continue
        t = int(d['t_ms'])
        if t < last: bad.append(f'line {n}: time goes back')
        last = t
        if d['kind'] not in KINDS: bad.append(f'line {n}: kind {d["kind"]}')
        if d['status'] not in STATUS: bad.append(f'line {n}: status {d["status"]}')
        if d['kind'] == 'meta': meta[d['name']] = d['value']
        elif d['kind'] == 'event': events.append((t, d['name'], d['value']))
        else:
            names[d['name']] = names.get(d['name'], 0) + 1
            if d['status'] in ('ok', 'stale', 'freshness_unknown') and d['value'] == '': bad.append(f'line {n}: {d["name"]} has no value')
            if d['status'] in ('unsupported', 'read_error') and d['value'] != '': bad.append(f'line {n}: {d["name"]} must be empty')
    bad += [f'meta {m} missing' for m in NEED if m not in meta]
    if not any(e[1] == 'stop' for e in events): notes.append('no stop event: still recording, or cut off')
    return bad, meta, events, names, notes

def system_rows(paths):
    """(ms on the goggles' clock, [(name, value, unit)]) for each line we know. The log has no year; 2024 is only a stand-in."""
    for p in paths:
        with open(p, encoding='utf-8', errors='replace') as f:
            for line in f:
                m = STAMP.match(line)
                if not m: continue
                for rx, fields in SYSTEM:
                    g = rx.search(line, m.end())
                    if not g: continue
                    try: t = datetime.strptime('2024-' + m[1], '%Y-%m-%d %H:%M:%S.%f')
                    except ValueError: break
                    yield round((t - datetime(2024, 1, 1)).total_seconds() * 1000), [(n, f'{int(v) / d:.1f}' if d > 1 else v, u) for (n, u, d), v in zip(fields, g.groups())]
                    break

def steady(rows):
    """(new stretch?, ms, values). One line with a wrong time stamp does not split a stretch: if any of the next three lines
    fits the old time again, the odd line gets the time of the line before it."""
    fits = lambda t, last: -BACK_MS <= t - last <= GAP_MS
    rows = iter(rows); ahead = deque(); last = None
    while True:
        while len(ahead) < 4:
            r = next(rows, None)
            if r is None: break
            ahead.append(r)
        if not ahead: return
        t, vals = ahead.popleft()
        new = last is None or not fits(t, last)
        if new and last is not None and any(fits(n[0], last) for n in ahead): new, t = False, last
        last = t if new else max(last, t)                     # lines of different threads can be a few ms out of order
        yield new, last, vals

def from_system(out, paths):
    base, ext = os.path.splitext(out); made = []; f = w = None; t0 = last = 0
    def end():
        if f: w.writerow([last - t0, 'event', 'stop', 'end_of_log', '', 'ok', 'import', '']); f.close()
    for new, t, vals in steady(system_rows(paths)):
        if new:
            end(); t0 = t; made.append(f'{base}_{len(made) + 1}{ext}')
            f = open(made[-1], 'x', newline=''); w = csv.writer(f, lineterminator='\n'); w.writerow(COLS)
            for k, v in (('schema', 'tgbb-0.2'), ('session', uuid.uuid4().hex[:12]), ('model', 'G3'), ('firmware', 'unknown'),
                         ('recorder', 'import:dji-system-log'), ('time_base', 'first_line')):
                w.writerow([0, 'meta', k, v, '', 'ok', 'import', ''])
        last = t
        for n, v, u in vals:
            none = n.endswith('_group_temp') and float(v) == 0  # DJI writes 0 when it has no reading (seen in real logs)
            w.writerow([last - t0, 'metric', n, '' if none else v, u, 'read_error' if none else 'ok', 'dji_system_log', ''])
    end()
    return made

def from_health(src, out):
    runs, cur, prev = [], [], -1.0
    for r in csv.DictReader(open(src, newline='')):
        try: up = float(r['uptime_s'])
        except (TypeError, ValueError, KeyError): continue
        if cur and up < prev: runs.append(cur); cur = []      # time since power-on went back: a new power-on
        cur.append(r); prev = up
    if cur: runs.append(cur)
    made = []
    for i, run in enumerate(runs, 1):
        base, ext = os.path.splitext(out)
        path = out if len(runs) == 1 else f'{base}_{i}{ext}'
        with open(path, 'x', newline='') as f:
            w = csv.writer(f, lineterminator='\n'); w.writerow(COLS)
            t0 = int(float(run[0]['uptime_s'])) * 1000
            for k, v in (('schema', 'tgbb-0.2'), ('session', uuid.uuid4().hex[:12]), ('model', 'unknown'), ('firmware', 'unknown'),
                         ('recorder', 'import:openofdm-health'), ('wall_start_unix', run[0]['time_unix'])):
                w.writerow([t0, 'meta', k, v, '', 'ok', 'import', ''])
            view = '0'
            for r in run:
                t = int(float(r['uptime_s'])) * 1000
                if r.get('event') == 'start': w.writerow([t, 'event', 'recorder_start', '', '', 'ok', 'openofdm_health', ''])
                if r.get('view') in ('0', '1') and r['view'] != view:
                    view = r['view']; w.writerow([t, 'event', 'mod_start' if view == '1' else 'mod_stop', 'open_ofdm', '', 'ok', 'openofdm_health', ''])
                for c, (name, unit, dji) in HEALTH.items():
                    v = r.get(c) or ''
                    st = 'read_error' if v == '' else 'freshness_unknown' if dji else 'ok'
                    w.writerow([t, 'metric', name, v, unit, st, 'dji_system_log' if dji else 'proc', ''])
        made.append(path)
    return made

if __name__ == '__main__':
    if len(sys.argv) == 3 and sys.argv[1] == 'check':
        bad, meta, ev, names, notes = check(sys.argv[2])
        print('meta', meta); print('events', ev); print('metrics', names); print('notes', notes or 'none'); print('problems', bad or 'none')
        sys.exit(1 if bad else 0)
    if len(sys.argv) == 4 and sys.argv[1] == 'from-health': print('\n'.join(from_health(sys.argv[2], sys.argv[3]))); sys.exit(0)
    if len(sys.argv) >= 4 and sys.argv[1] == 'from-system': print('\n'.join(from_system(sys.argv[2], sys.argv[3:])) or 'nothing found'); sys.exit(0)
    print(__doc__); sys.exit(2)
