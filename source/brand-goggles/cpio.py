"""the start-up archive of Linux (cpio "newc"), with Python only. SPDX: MIT"""
import os, stat
def entry(name, mode, data=b'', ino=0, rdev=(0, 0)):
    n = name.encode() + b'\0'; h = b'070701' + b''.join(b'%08X' % v for v in (ino, mode, 0, 0, 1, 0, len(data), 0, 0, *rdev, len(n), 0)); b = h + n; b += bytes(-len(b) % 4); return b + data + bytes(-len(data) % 4)
END = entry('TRAILER!!!', 0)
def tree(top):
    out = []; ino = 1
    for r, ds, fs in os.walk(top):
        ds.sort()
        for n in sorted(ds + fs):
            p = os.path.join(r, n); s = os.lstat(p); rel = os.path.relpath(p, top); ino += 1
            if stat.S_ISLNK(s.st_mode): out.append(entry(rel, 0o120777, os.readlink(p).encode(), ino))
            elif stat.S_ISDIR(s.st_mode): out.append(entry(rel, 0o40755, b'', ino))
            else: out.append(entry(rel, 0o100000 | s.st_mode & 0o777, open(p, 'rb').read(), ino))
    return b''.join(out) + END
if __name__ == '__main__': import sys; open(sys.argv[2], 'wb').write(tree(sys.argv[1]))
