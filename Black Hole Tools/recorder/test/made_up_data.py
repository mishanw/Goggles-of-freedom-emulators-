"""Makes a recording with invented values, for test_recorder.py. python3 made_up_data.py OUT.csv
Nothing in it comes from real goggles. SPDX-License-Identifier: AGPL-3.0-or-later"""
import math, sys

def write(path, seconds=1800):
    rows, w = [], lambda t, *r: rows.append(','.join(map(str, (t, *r))))
    for k, v in (('schema', 'tgbb-0.2'), ('session', 'demo00000001'), ('model', 'G3'), ('firmware', 'unknown'), ('recorder', 'made-up')):
        w(0, 'meta', k, v, '', 'ok', 'demo', '')
    m = lambda t, n, v, u, st='ok': w(t, 'metric', n, v, u, st, 'demo', 0)
    for s in range(1, seconds + 1):
        t = s * 1000; warm = 1 - math.exp(-s / 400)
        m(t, 'fan_duty', 45 + s % 7, '%'); m(t, 'fan_target', 35 + int(25 * warm), '%'); m(t, 'fan_speed', 3000 + int(4000 * warm) + s * 37 % 200, 'rpm')
        m(t, 'battery_voltage', 8200 - s // 4 + s * 13 % 40, 'mV')
        if s % 2 == 0:
            m(t, 'battery_charge', 90 - s // 60, '%'); m(t, 'battery_charging', int(s > 900), 'bool'); m(t, 'battery_current_raw', s * 31 % 300 - 100, 'raw')
            m(t, 'battery_temp', f'{22 + 9 * warm:.1f}', 'degC')
        if s % 6 == 0:
            for g, top in (('e3t', 30), ('s2', 28), ('rf', 25)): m(t, f'dji_{g}_group_temp', f'{25 + top * warm:.1f}', 'degC')
            # DJI writes 0 when it has no reading: no value, status read_error
            if s % 60: m(t, 'dji_panel_group_temp', f'{24 + 8 * warm:.1f}', 'degC')
            else: m(t, 'dji_panel_group_temp', '', 'degC', 'read_error')
    w(seconds * 1000, 'event', 'stop', 'end', '', 'ok', 'demo', '')
    open(path, 'w', newline='').write('t_ms,kind,name,value,unit,status,source,age_ms\n' + '\n'.join(rows) + '\n')

if __name__ == '__main__': write(sys.argv[1])
