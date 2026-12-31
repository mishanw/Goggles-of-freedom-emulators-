"""The other half of the pretend video chip (src/vdec.c): H.264 or H.265 comes out of the goggles through a port, this computer's ffmpeg decodes it, the pictures go back. SPDX: MIT"""
import collections, os, shutil, struct, subprocess, threading, time
HEAD = struct.Struct('<4sIIIQII'); MAGIC = b'G3VC'
def ffmpeg():
    h = os.path.join(os.path.dirname(os.path.abspath(__file__)), 'ffmpeg.exe'); return shutil.which('ffmpeg') or (h if os.path.isfile(h) else None)
class Chip:
    """reads one connection until it closes"""
    def __init__(self, sock): self.s = sock; self.p = None; self.lock = threading.Lock(); self.pictures = 0; threading.Thread(target=self.run, daemon=True).start()
    def get(self, n):
        b = bytearray()
        while len(b) < n:
            d = self.s.recv(min(1 << 20, n - len(b)))
            if not d: raise OSError('closed')
            b += d
        return bytes(b)
    def put(self, kind, w=0, h=0, pts=0, b=b''):
        with self.lock: self.s.sendall(HEAD.pack(MAGIC, kind, w, h, pts, len(b), 0) + b)
    def end(self):
        p, self.p = self.p, None
        if p: p.kill(); p.wait(); self.t.join(5)
    def begin(self, w, h, codec):
        self.end(); ff = ffmpeg(); self.wait = collections.deque(); self.told = False
        if not ff: self.told = True; t = 'The mod wants to show video. That needs ffmpeg on this computer.'; print('\n[video] ' + t, flush=True); self.put(5, b=t.encode()); return
        f = 'hevc' if codec == 1 else 'h264'; self.aud = b'\0\0\0\1\x46\1\x50' if codec == 1 else b'\0\0\0\1\x09\xf0'      # "a new picture begins": so that the one before is not held back
        p = self.p = subprocess.Popen([ff, '-hide_banner', '-loglevel', 'error', '-probesize', '32', '-analyzeduration', '0', '-fflags', 'nobuffer', '-flags', 'low_delay', '-threads', '1', '-f', f, '-i', '-', '-an', '-fps_mode', 'passthrough', '-vf', f'scale={w}:{h},format=nv12', '-f', 'rawvideo', '-'], stdin=subprocess.PIPE, stdout=subprocess.PIPE, stderr=subprocess.DEVNULL, bufsize=0)
        def pictures():
            n = w * h * 3 // 2; b = bytearray()
            while True:
                d = p.stdout.read(n - len(b))
                if not d: return
                b += d
                if len(b) < n: continue
                while len(self.wait) > 1 and time.time() - self.wait[0][1] > 1: self.wait.popleft()      # pieces that gave no picture
                pts = self.wait.popleft()[0] if self.wait else 0; self.pictures += 1
                try: self.put(4, w, h, pts, bytes(b))
                except OSError: return
                b = bytearray()
        self.t = threading.Thread(target=pictures, daemon=True); self.t.start(); print(f'\n[video] A mod shows {"H.265" if codec == 1 else "H.264"} video, {w} x {h}. This computer decodes it in the place of the goggles\' video chip.', flush=True)
    def run(self):
        try:
            while True:
                m, kind, w, h, pts, n, codec = HEAD.unpack(self.get(HEAD.size))
                if m != MAGIC or n > 1 << 24: return
                b = self.get(n)
                if kind == 1: self.begin(w, h, codec)
                elif kind == 2 and self.p:
                    self.wait.append((pts, time.time()))
                    try: self.p.stdin.write(b + self.aud)
                    except OSError: self.put(5, b=b'ffmpeg ended')
                elif kind == 3: self.end(); self.put(3)
        except OSError: pass
        finally: self.end()
