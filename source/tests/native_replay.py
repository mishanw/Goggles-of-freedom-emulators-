"""Exercise the host source through the real live message queue without QEMU."""
from pathlib import Path
import sys, threading, time
sys.path.insert(0, str(Path(__file__).resolve().parents[1]))
import live

class Sink(live.Live):
    def __init__(self):
        self.cv = threading.Condition()
        self.queue = {}
        self.said = self.child = None
        self.tell = print
        self.dead = False
        self.thread = threading.current_thread()
        self.now = (0,)
        self.n = self.shown = 0
        self.times = []
        self.start_time = time.monotonic()

    def show(self, *args):
        super().show(*args)
        self._next()
        if self.now[0] == 3: self._next()
        assert len(self.now[5]) == 1280 * 720 * 3
        if self.shown == 1: self.startup = time.monotonic() - self.start_time
        if self.shown == 31:
            self.first = time.monotonic()
        if self.shown == 181:
            print('first frame', self.startup, 'fps', 150/(time.monotonic()-self.first))
            raise live.Stop

for kind in ('avatar', 'ascent'):
    sink = Sink()
    try:
        live.SOURCES[kind + '-pc'](sink, 'test')
    except live.Stop:
        assert sink.shown == 181 and sink.child is None
