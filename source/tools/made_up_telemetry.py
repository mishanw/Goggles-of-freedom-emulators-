"""Writes etc/telemetry.csv: INVENTED battery, fan and temperature readings, at about the pace DJI's log has them. Not from any real goggles. SPDX: MIT"""
import math, sys
rows = []
for ms in range(0, 1800000, 1000):
    s = ms / 1000; rows.append((ms + 400, 'battery_voltage', round(8200 - s * .4 + 6 * math.sin(s / 7)), 'mV'))
    fan = min(60, 20 + s / 10); duty = round(fan * .85)
    for n, v, u in (('fan_duty', duty, '%'), ('fan_target', round(fan), '%'), ('fan_speed', round(fan * 100 + 40 * math.sin(s / 3)), 'rpm')): rows.append((ms + 700, n, v, u))
    if ms % 2000 == 0:
        for n, v, u in (('battery_charge', max(0, 95 - round(s / 45)), '%'), ('battery_charging', 0, 'bool'), ('battery_current_raw', round(100 + 20 * math.sin(s / 11)), 'raw'), ('battery_temp', round(22 + 6 * (1 - math.exp(-s / 600))), 'degC')): rows.append((ms, n, v, u))
    if ms % 6000 == 0:
        for n, a, b in (('e3t', 30, 25), ('s2', 28, 22), ('rf', 27, 20), ('panel', 25, 10)): rows.append((ms + 900, f'dji_{n}_group_temp', round(a + b * (1 - math.exp(-s / 300)), 1), 'degC'))
open(sys.argv[1], 'w').writelines(f'{t},metric,{n},{v},{u}\n' for t, n, v, u in sorted(rows, key=lambda r: r[0]))
