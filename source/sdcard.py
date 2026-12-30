"""A pretend SD card for the emulator: a disk that takes data no faster than it is told, and that stands still now and then, as real cards do.
Served to QEMU over NBD. Card(path, size_mb, mbps, stall_ms, every_s): mbps 0 = as fast as this computer can."""
import os, socket, struct, threading, time
class Card:
    def __init__(self, path, size_mb, mbps=0, stall_ms=0, every_s=5):
        self.path, self.size, self.mbps, self.stall, self.every = path, size_mb << 20, mbps, stall_ms / 1000, every_s
        self.sock = path + '.nbd'; self.written = 0; self.stalls = 0; self.busy = 0.; self.next = None
        self.f = os.open(path, os.O_RDWR | os.O_CREAT); os.ftruncate(self.f, self.size)
        if os.path.exists(self.sock): os.unlink(self.sock)
        s = self.s = socket.socket(socket.AF_UNIX); s.bind(self.sock); s.listen(1); threading.Thread(target=self.run, daemon=True).start()
    def set(self, mbps, stall_ms=0, every_s=5): self.mbps, self.stall, self.every, self.next = mbps, stall_ms / 1000, every_s, None
    def get(self, c, n):
        b = bytearray(n); v = memoryview(b); k = 0
        while k < n:
            r = c.recv_into(v[k:])
            if not r: raise EOFError
            k += r
        return b
    def run(self):
        while True:
            try: c, _ = self.s.accept()
            except OSError: return
            try: self.talk(c)
            except (EOFError, OSError): pass
            c.close()
    def talk(self, c):
        c.sendall(b'NBDMAGICIHAVEOPT' + struct.pack('>H', 3)); self.get(c, 4)
        while True:                                                     # options
            _, opt, n = struct.unpack('>8sII', self.get(c, 16)); d = self.get(c, n); rep = lambda t, b=b'': c.sendall(struct.pack('>QIII', 0x3e889045565a9, opt, t, len(b)) + b)
            if opt in (6, 7): rep(3, struct.pack('>HQH', 0, self.size, 0x1 | 0x4)); rep(1);
            elif opt == 2: rep(1); return
            else: rep(0x80000001); continue
            if opt == 7: break
        while True:
            _, fl, ty, h, off, n = struct.unpack('>IHHQQI', self.get(c, 28)); ok = lambda e=0: c.sendall(struct.pack('>IIQ', 0x67446698, e, h))
            if ty == 0: d = os.pread(self.f, n, off); ok(); c.sendall(d)
            elif ty == 1:
                d = self.get(c, n); now = time.monotonic(); start = max(now, self.busy)
                if self.stall:
                    if self.next is None: self.next = now + self.every
                    if start >= self.next: start += self.stall; self.next = start + self.every; self.stalls += 1        # the card tidies up: nothing moves
                os.pwrite(self.f, d, off); self.busy = start + (n / (self.mbps * 1e6) if self.mbps else 0); w = self.busy - time.monotonic()
                if w > 0: time.sleep(w)
                self.written += n; ok()
            elif ty == 2: return
            elif ty == 3: ok()
            else: ok(22)
    def close(self): self.s.close(); os.close(self.f); os.path.exists(self.sock) and os.unlink(self.sock)
