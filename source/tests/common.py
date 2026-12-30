"""Helpers for the tests: an installed pair of goggles, what 'the stock menu is up' means, what may have changed."""
import hashlib, os, shutil, subprocess, sys, time
sys.path.insert(0, os.path.dirname(os.path.dirname(os.path.abspath(__file__)))); import g3emu
T = g3emu.TGD; STAGE = '/data/tinkerglass/tmp/stage-0123456789abcdef'
WORK = os.environ.get('G3WORK', '/tmp/g3tests')
def say(*a): print(f'{time.strftime("%H:%M:%S")}', *a, flush=True)
def copy_disks(src, dst):
    shutil.rmtree(dst, True); os.makedirs(dst)
    for d in ('system', 'vendor', 'data', 'cache', 'blackbox', 'inbox'):
        if os.path.exists(f'{src}/{d}.img'): subprocess.run(['cp', '--sparse=always', f'{src}/{d}.img', f'{dst}/{d}.img'], check=True)
def on(work, **k):
    e = g3emu.Emu(work, **k); i = f'{work}/inbox.img'
    if os.path.exists(i): e.inbox = i
    e.on(); e.ready(90); return e
def unpack(e, what='full'): e.sh(f'mkdir -p {STAGE} && cp -r /tmp/inbox/{what}/. {STAGE}/ && chmod 755 {STAGE}/files/bin/tgd && sync', 60, True)
def commit(e): return e.sh(f'{STAGE}/files/bin/tgd commit {STAGE}', 60)
def installed(name, folder, what, config={}):
    """disks with the mods installed and set to start at power-on"""
    w = f'{WORK}/base-{name}'; shutil.rmtree(w, True); os.makedirs(w); e = g3emu.Emu(w); e.set_inbox(folder); e.on(); e.ready(90); unpack(e, what); r = commit(e); assert r[0] == 0, r
    for f, t in config.items(): e.sh(f'mkdir -p /data/tinkerglass/config; echo "{t}" > /data/tinkerglass/config/{f}.conf', check=True)
    while e.uptime() < 20: time.sleep(1)                   # DJI's start-up reads (and takes) the saved command at about 11-15 s
    r = e.sh(f'{T} arm; sync'); say('arm:', r[1].strip()); e.off(); return w
def menu(e):
    """'stock', 'mods' or 'none': which menu program is up, looked at from outside Tinkerglass; it must be up twice, 4 s apart"""
    q = 'for p in $(pidof dji_glasses); do if grep -q loader.so /proc/$p/maps; then echo mods $p; else echo stock $p; fi; done'
    a = e.sh(q)[1].split('\n')[0]; time.sleep(4); b = e.sh(q)[1].split('\n')[0]
    return a.split()[0] if a and a == b else 'none'
def settled(e, want, limit=90):
    end = time.time() + limit; m = '?'
    while time.time() < end:
        m = menu(e)
        if m == want: return m
    return m
def field(e, name): return next((l.split(': ', 1)[1] for l in e.sh(f'{T} status')[1].splitlines() if l.startswith(name + ': ')), '?')
def stock_files(e): return e.sh('cut -d" " -f3 /system/etc/g3/vendor.sha256 | xargs sha256sum | cmp - /system/etc/g3/vendor.sha256')[0] == 0
def digest(p): return hashlib.sha256(open(p, 'rb').read()).hexdigest()
def fsck(work, *disks):
    """does each disk come clean after its journal is replayed, as a start does?"""
    bad = []
    for d in disks or ('vendor', 'data', 'cache'):
        t = f'{work}/{d}.check'; subprocess.run(['cp', '--sparse=always', f'{work}/{d}.img', t], check=True)
        subprocess.run(['e2fsck', '-p', t], capture_output=True); r = subprocess.run(['e2fsck', '-fn', t], capture_output=True, text=True); os.unlink(t)
        if r.returncode: bad.append(f'{d}: {r.stdout[-300:]}')
    return bad
