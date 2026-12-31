"""Turns Tinkerglass's release (tinkerglass-VERSION.zip) and mods' release zips into what Tinkerglass's installer takes on the goggles.
Follows host/core/src/plan.ts of Tinkerglass (https://github.com/tinkerglass-org/tinkerglass). SPDX-License-Identifier: AGPL-3.0-or-later
usage: g3install.py OUT_FOLDER ZIP... [mod,mod,...]     g3emu.py uses it by itself for the zips in the mods folder"""
import hashlib, io, json, os, re, sys, tarfile, zipfile
ONE = re.compile(r'[A-Za-z0-9._-]+(/[A-Za-z0-9._-]+)*')
class Bad(Exception): pass
HERE = os.path.dirname(os.path.abspath(__file__)); MODEL = open(os.path.join(HERE, 'MODEL')).read().strip() if os.path.exists(os.path.join(HERE, 'MODEL')) else 'g3'; G2, N3 = MODEL in ('g2', 'integra'), MODEL == 'n3'
PLAT, GOGGLES = dict(g2=('zv900', 'Goggles 2'), n3=('zv300', 'Goggles N3'), integra=('zv901', 'Goggles Integra')).get(MODEL, ('zv902', 'Goggles 3'))
def core(i): return i.startswith('core.')
def clean(s): return re.sub(r'[\t\r\n]', ' ', s if isinstance(s, str) else json.dumps(s))
def read(paths):
    """-> (Tinkerglass's bundle.json, its files, {id: (manifest, file entries)}, ids that came as mods of their own)"""
    base, data, mods, own, sdk = None, {}, {}, [], {}
    for p in sorted(paths):
        try: z = zipfile.ZipFile(p)
        except zipfile.BadZipFile: raise Bad(f'{os.path.basename(p)} is not a zip file')
        names = set(z.namelist()); n = os.path.basename(p)
        def take(f):
            if not ONE.fullmatch(f['path']) or '..' in f['path'].split('/') or f['mode'] not in ('0755', '0644'): raise Bad(f'{n}: bad file entry {f["path"]}')
            if 'files/' + f['path'] not in names: raise Bad(f'{n} lacks {f["path"]}')
            b = z.read('files/' + f['path'])
            if len(b) != f['size'] or hashlib.sha256(b).hexdigest() != f['sha256']: raise Bad(f'{n}: {f["path"]} is damaged')
            data[f['path']] = b
        if 'bundle.json' in names:
            if base: raise Bad('more than one Tinkerglass zip: keep only one')
            base = json.loads(z.read('bundle.json'))
            for f in base['runtime']['files']: take(f)
            for m in base['mods']:
                i = m['manifest']['id']
                if i in own: continue                          # a zip of its own wins
                for f in m['files']: take(f)
                mods[i] = (m['manifest'], m['files'])
        elif 'release.json' in names:
            r = json.loads(z.read('release.json')); i = r['manifest']['id']
            if core(i) or i in own: raise Bad(f'{n}: the mod {i} is there twice')
            for f in r['files']:
                if not f['path'].startswith(f'mods/{i}/'): raise Bad(f'{n}: {f["path"]} is outside the mod')
            for f in r['files']: take(f)
            mods[i] = (dict(r['manifest']), r['files']); own.append(i); sdk[i] = r.get('sdk', '0.0.0')
        elif any(x.endswith('mod.json') for x in names): raise Bad(f'{n} is a mod\'s source, not its release. Get tinkerglass-mod.zip from the mod\'s releases page')
        else: raise Bad(f'{n} is neither Tinkerglass nor a Tinkerglass mod')
    if not base: raise Bad('Tinkerglass itself is missing: put tinkerglass-VERSION.zip from https://github.com/tinkerglass-org/tinkerglass/releases there too')
    return base, data, mods, own, sdk
def fits(want, have):
    """^1.5.0 against 1.10.0; anything else than ^ is not judged"""
    w = re.fullmatch(r'\^(\d+)\.(\d+)\.(\d+)', want); h = re.match(r'(\d+)\.(\d+)\.(\d+)', have)
    if not w or not h: return True
    w, h = [tuple(map(int, x.groups())) for x in (w, h)]; return w[0] == h[0] and h >= w
def menu(ms):
    rows = []
    for m in ms:
        i = m['id']; root = 'core' if core(i) else f'mods/{i}'
        for k, e in enumerate(m.get('menu') or []):
            rows.append((e.get('priority', 500), '\t'.join([f'{i}.{k}', str(e.get('priority', 500)), clean(e['label']).strip(), clean(e.get('subtitle', '')).strip(), f'{root}/{e["icon"]}' if e.get('icon') else '',
                         f'{root}/bin/{e["run"]}', ' '.join(e.get('args') or [])] + ([e['kind'], e.get('state', '')] if e.get('kind') else []))))
    if len(rows) > 32: raise Bad('too many menu entries: choose fewer mods')
    return ''.join(l + '\n' for _, l in sorted(rows, key=lambda r: r[0]))
def settings(ms):
    out = [['tinkerglass-settings', '1']]; one = lambda v: '1' if v is True else '0' if v is False else str(v)
    for m in ms:
        i, h, cfg = m['id'], m.get('home'), m.get('config') or {}; every = [] if core(i) else sorted(((e, k) for k, e in enumerate(m.get('menu') or []) if e.get('kind') != 'hidden'), key=lambda x: x[0].get('priority', 500))
        if not cfg and not h and not every: continue
        out.append(['mod', i, clean(m['name'])])
        if h:
            first = next((e for e in m.get('menu') or [] if e.get('kind') != 'hidden'), None)
            out.append(['home', i, str(h.get('order', 500)), h.get('glyph', ''), h.get('status', 'status'), clean(first['label'] if first else m['name']), h.get('idle', ''), h.get('hint', '')])
            if h.get('card'): out.append(['card', i])
            if h.get('footer'): out.append(['footer', i, h['footer']])
            if h.get('pills'): out.append(['pills', i, '|'.join(h['pills'])])
            for l in h.get('logs') or []: out.append(['log', i, l['label'], l['file']])
            pg = m.get('page') or {}
            if pg.get('status'): out.append(['page', i, clean(pg.get('idle', '')), clean(pg.get('hint', ''))])
        for e, k in every: out.append(['open', i, f'{i}.{k}', clean(e.get('page_label', e['label']))])
        for k, f in cfg.items():
            t, d = f['type'], f.get('default')
            if t == 'bool': out.append(['bool', i, k, one(bool(d)), f['label']])
            elif t == 'enum': out.append(['enum', i, k, str(d), f['label'], '|'.join(map(str, f.get('options') or []))])
            elif t == 'string': out.append(['string', i, k, clean(d), clean(f['label'])])
            else: out.append(['int', i, k, str(d), f['label'], '|'.join(map(str, [f.get('min', 0), f.get('max', 100), f.get('step', 1)] + ([f['unit']] if f.get('unit') else [])))])
            if f.get('live'): out.append(['live', i, k])
            if f.get('secret'): out.append(['secret', i, k])
            for ref, w in (f.get('when') or {}).items(): out.append(['when', i, k, ref, '|'.join(one(v) for v in (w if isinstance(w, list) else [w]))])
    return ''.join('\t'.join(l) + '\n' for l in out)
def plan(paths, want=None):
    """-> ({path: (bytes, executable)}, the ids of the mods, notes). want None: every mod with a zip of its own, what those need, Tinkerglass's own default ones and Analog"""
    base, data, mods, own, sdk = read(paths); notes = []
    if (base.get('platform') or 'zv902') != PLAT: raise Bad(f'this Tinkerglass zip is not for the {GOGGLES}' + (f': it takes one built for them (its name ends in {PLAT}.zip)' if G2 or N3 else ''))
    chosen = [i for i in mods if core(i)]
    def add(i, why):
        if i in chosen: return
        if i not in mods: raise Bad(f'{why}, but the mod "{i}" is not there')
        chosen.append(i); r = mods[i][0].get('requires') or {}
        for k in r: add(k, f'{i} needs {k}' + (f' {r[k]}' if isinstance(r, dict) else ''))
    for i in (own + [i for i in mods if i not in own and (mods[i][0].get('default') or i == 'analog') and (not (G2 or N3) or PLAT in (mods[i][0].get('platforms') or {}))] if want is None else want): add(i, f'{i} was chosen')
    for i in chosen:
        m = mods[i][0]
        for c in m.get('conflicts') or {}:
            if c in chosen: raise Bad(f'{i} and {c} can\'t be installed together: choose one')
        p = m.get('platforms')
        if (p or G2 or N3) and PLAT not in (p or {}) and not core(i): raise Bad(f'{m["name"]} is not made for the {GOGGLES}')
        if not core(i) and (not fits(m.get('sdk', ''), base['sdk']) or not fits('^' + sdk.get(i, '0.0.0'), base['sdk']) and i in sdk):
            raise Bad(f'{m["name"]} {m["version"]} needs a newer Tinkerglass than {base["version"]} (it was built with mod SDK {sdk.get(i, m.get("sdk"))}, this one has {base["sdk"]})')
    ms = [mods[i][0] for i in chosen]; files = [dict(f) for f in base['runtime']['files']] + [dict(f) for i in chosen for f in mods[i][1]]
    def made(path, text): b = text.encode(); data[path] = b; files.append(dict(path=path, sha256=hashlib.sha256(b).hexdigest(), size=len(b), mode='0644', label='file'))
    made('menu', menu(ms)); made('settings', settings(ms))
    if N3: made('sepolicy', 'emulator stand-in: patched copy of the goggles\' own SELinux policy\n')       # on real ones the installer makes it from /vendor/etc/selinux/precompiled_sepolicy
    for m in ms: made(f'manifests/{m["id"]}.json', json.dumps(m, ensure_ascii=False, separators=(',', ':')))
    order = {c: k for k, c in enumerate('_-,;:!?./')}; files.sort(key=lambda f: ([(0, order[c]) if c in order else (1, c.lower()) for c in f['path']], f['path'].swapcase()))
    ident = hashlib.sha256(''.join(f'{f["path"]} {f["sha256"]}\n' for f in files).encode()).hexdigest()[:8]; first = {'core.display': 0, 'core.menu': 1}
    pre = sorted((m['id'] for m in ms if (m.get('build') or {}).get('preload')), key=lambda i: (first.get(i, 100), i))
    ix = ['tinkerglass-index 1', f'version {base["version"]}', f'id {ident}', f'sdk {base["sdk"]}'] + [f'file {f["path"]} {f["mode"]} {f["label"]} {f["sha256"]} {f["size"]}' for f in files] + ['preload lib/loader.so']
    ix += [f'preload core/{i[5:]}.so' if core(i) else f'preload mods/{i}/{i}.so' for i in pre] + [f'mod {m["id"]} {m["version"]} {"core" if core(m["id"]) else "mod"}' for m in ms] + [f'dir {i[5:] if core(i) else i}' for i in chosen] + ['boot_rc boot.rc'] * any(f['path'] == 'boot.rc' for f in files)
    out = {'index': (('\n'.join(ix) + '\n').encode(), False)}; out.update({'files/' + f['path']: (data[f['path']], f['mode'] == '0755') for f in files})
    return out, [f'{m["name"]} {m["version"]}' for m in ms if not core(m['id'])], notes
def tar(path, files):
    """the same as a tar file, which the emulator reads as a disk"""
    with tarfile.open(path, 'w', format=tarfile.USTAR_FORMAT) as t:
        for n, (b, x) in files.items(): i = tarfile.TarInfo(n); i.size = len(b); i.mode = 0o755 if x else 0o644; t.addfile(i, io.BytesIO(b))
if __name__ == '__main__':
    a = sys.argv[2:]; want = a.pop().split(',') if a and not a[-1].endswith('.zip') else None
    try: f, m, n = plan(a, want)
    except Bad as e: sys.exit(str(e))
    for p, (b, x) in f.items():
        q = os.path.join(sys.argv[1], p); os.makedirs(os.path.dirname(q), exist_ok=True); open(q, 'wb').write(b); os.chmod(q, 0o755)
    print(', '.join(m)); print(*n, sep='\n')
