"""How much antenna data fits on an SD card? OpenOFDM's real recorder, fed made-up data at the real rates, writes to a pretend card with a set speed and set pauses.
The card is formatted ext4, so that the data goes straight to it (FAT takes a detour through memory, which the pretend processor can only do at 25 MB/s); that way
it has been seen to keep up with 250 MB/s. SLOW=2 runs data and card at half speed with pauses twice as long, if a computer can't keep up. usage: sdcard.py <folder with sdcap> <name:data:video:card:pause ms:every s:queue MB[:snapshot s:every s]> ..."""
from common import *; import re
import sdcard as X
SLOW = float(os.environ.get('SLOW', 1)); SECS = float(os.environ.get('SECS', 10))
def model(data, video, card, pause, every, queue, snap=0, severy=0, secs=SECS):
    """the same by arithmetic, in steps of 1 ms: queue in MB (2^20), pieces of 8 MiB, the video goes first"""
    dt = .001; MiB = 1.048576; q = vq = lost = top = 0.; nxt = every; hold = 0.; piece = 0.; t = 0.
    while t < secs:
        on = not snap or (t % severy) < snap; q += data * dt * on; vq += video * dt
        if q > queue * MiB: lost += q - queue * MiB; q = queue * MiB
        top = max(top, q); room = card * dt
        if pause and t >= nxt and hold <= 0: hold = pause / 1000; nxt = t + hold + every
        if hold > 0: hold -= dt; room = 0
        v = min(vq, room); vq -= v; room -= v
        if piece <= 0 and q >= 8 * MiB: piece = 8 * MiB
        if piece > 0:
            w = min(piece, room); piece -= w
            if piece <= 1e-9: q -= 8 * MiB; piece = 0
        t += dt
    return lost, top / MiB
if __name__ == '__main__' and __doc__:
    jobs = [j.split(':') for j in sys.argv[2:]]; w = f'{WORK}/sd-{os.getpid()}'; shutil.rmtree(w, True); os.makedirs(w); c = X.Card(f'{w}/card.img', 8000)
    subprocess.run(['mke2fs', '-q', '-F', '-t', 'ext4', '-E', 'lazy_itable_init=0', c.path], check=True, capture_output=True); e = g3emu.Emu(w, append='g3.noboot'); e.card = c; e.set_inbox(sys.argv[1]); e.on(); e.ready(90)
    e.sh('mkdir -p /tmp/sd && mount -t ext4 /dev/$(grep -l SDCARD /sys/block/vd*/serial | cut -d/ -f4) /tmp/sd && cp /tmp/inbox/sdcap /data/ && chmod 755 /data/sdcap', check=True)
    for j in jobs:
        name, (data, video, card, pause, every, queue), sn = j[0], map(float, j[1:7]), list(map(float, j[7:9])); c.set(card / SLOW, pause * SLOW, every * SLOW); c.stalls = 0
        r = e.sh(f'/data/sdcap /tmp/sd/OpenOFDM {data / SLOW} {SECS * SLOW} {queue:.0f} {video / SLOW} {" ".join(str(x * SLOW) for x in sn)} 2>/dev/null; rm -rf /tmp/sd/OpenOFDM; sync', int(SECS * SLOW + 200))[1]
        g = dict(re.findall(r'(\w+)=([-\d.]+)', r)); m = model(data, video, card, pause, every, queue, *sn); v = re.search(r'behind (\d+)', r); sent = float(g.get('sent', 0)) or 1
        say(f'{name}: data {data:g} video {video:g} card {card:g} MB/s, {c.stalls} pauses of {pause:g} ms | lost {float(g.get("lost", -1)):.0f} of {sent:.0f} MB ({100 * float(g.get("lost", 0)) / sent:.0f} %), first after {float(g.get("first", -1)) / SLOW:.2f} s, queue {g.get("queue")} of {queue:.0f} MB'
            f'{f", video at most {int(v[1]) / SLOW:.0f} ms behind" if v else ""}, source late {float(g.get("source_late", 0)) / SLOW:.0f} ms | arithmetic: lost {m[0]:.0f} MB, queue {m[1]:.0f} MB' + ('' if g else f' ?? {r[:200]}'))
    e.power_cut(); c.close(); shutil.rmtree(w)
