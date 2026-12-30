"""Lines up a goggles recording with DJI's system logs and makes a folder that the emulator plays back as if it were live.
  replay.py OUT --video DVR.MOV --video-start "12-30 18:04:05" --logs system.log.3 system.log.2 system.log.1 system.log   [--before 40] [--seconds 60] [--shift 0.0] [--fps 5]
Logs oldest first. --video-start: the goggles' own clock when the recording began (its file date less its length, or the overlay). --before: seconds of
log ahead of the picture, for the start of the emulator and the mods. --shift: correction in seconds if picture and log are apart. Then: Emu.set_inbox(folder that has OUT as 'replay').
Everything stays on this computer: the logs are played whole, so don't pass the folder on (it can hold serial numbers)."""
import argparse, os, re, struct, subprocess, datetime as D
def t(s): return D.datetime.strptime('2024-' + s, '%Y-%m-%d %H:%M:%S.%f' if '.' in s else '%Y-%m-%d %H:%M:%S')
a = argparse.ArgumentParser(); a.add_argument('out'); a.add_argument('--video'); a.add_argument('--video-start'); a.add_argument('--logs', nargs='+', required=True)
a.add_argument('--before', type=float, default=40); a.add_argument('--seconds', type=float, default=60); a.add_argument('--shift', type=float, default=0); a.add_argument('--fps', type=int, default=5); o = a.parse_args()
os.makedirs(o.out, exist_ok=True); S = re.compile(r'(\d\d-\d\d \d\d:\d\d:\d\d\.\d{3}) '); lines = [l for p in o.logs for l in open(p, errors='replace')]
stamps = [t(m[1]) for l in lines if (m := S.match(l))]; assert stamps, 'no times in the logs'
start = t(o.video_start) + D.timedelta(seconds=o.shift) if o.video_start else stamps[0] + D.timedelta(seconds=o.before)
lo, hi = start - D.timedelta(seconds=o.before), start + D.timedelta(seconds=o.seconds); keep = []; on = False; first = None
for l in lines:
    m = S.match(l)
    if m: on = lo <= t(m[1]) < hi; first = first or (t(m[1]) if on else None)
    if on: keep.append(l)
assert keep, f'the logs ({min(stamps):%m-%d %H:%M:%S} to {max(stamps):%m-%d %H:%M:%S}) do not cover {lo:%m-%d %H:%M:%S} to {hi:%m-%d %H:%M:%S}'
open(f'{o.out}/system.log', 'w').writelines(keep); print(f'{len(keep)} log lines, {len([1 for l in keep if S.match(l)])} with a time')
if o.video:
    w, h = 960, 540; wait = max(0, (start - first).total_seconds())
    with open(f'{o.out}/video.g3y', 'wb') as f: f.write(struct.pack('<4s4I', b'G3Y1', w, h, 1000 // o.fps, int(wait * 1000))); f.flush(); subprocess.run(['ffmpeg', '-v', 'error', '-i', o.video, '-t', str(o.seconds), '-an', '-vf', f'fps={o.fps},scale={w}:{h}', '-pix_fmt', 'nv12', '-f', 'rawvideo', '-'], stdout=f, check=True)
    print(f'picture starts {wait:.1f} s after the first log line; {os.path.getsize(f"{o.out}/video.g3y") >> 20} MB')
