"""Offline protocol, option and marker checks. Run after building native/iq-rx."""
import io
import os
import time
from concurrent.futures import ThreadPoolExecutor
from pathlib import Path
import struct
import subprocess
import sys
import tempfile
import unittest
from unittest.mock import Mock, MagicMock

sys.path.insert(0, str(Path(__file__).resolve().parents[1]))
import hostdecode
import live
from native import display_probe, guestbench, send_iq


def packet(fmt=1, n=1, seq=0, lost=0, data=b'\x00'):
    return struct.pack('<4sHBBHHI',b'IQP1',seq,fmt,5,n,128,lost)+data


class Tests(unittest.TestCase):
    def test_no_redundant_capture(self):
        source, emu = Mock(), Mock()
        source.cv = MagicMock()
        frame = bytes(960*540*3)

        def publish(timeout):
            source.picture = source.mark(960,540,frame,(1920,1080))

        def capture(cmd, filename, format):
            Path(filename).write_bytes(b'P6\n960 540\n255\n' + source.picture)

        source.cv.wait.side_effect = publish
        emu.qmp.side_effect = capture
        result = display_probe.track(emu,source,3)
        self.assertEqual(result['observed'],3)
        self.assertEqual(result['dumps'],3)
        self.assertIsNone(source.mark)

    @unittest.skipUnless(hasattr(os, 'mkfifo'), 'POSIX screenshot transport')
    def test_camera_clock_and_pipe(self):
        source, emu = Mock(), Mock()
        source.cv = MagicMock()
        frame = bytes(960*540*3)

        def publish(timeout):
            source.picture = source.mark(960,540,frame,(1920,1080),time.monotonic()-.05)

        def capture(cmd, filename, format):
            Path(filename).write_bytes(b'P6\n960 540\n255\n' + source.picture)

        source.cv.wait.side_effect = publish
        emu.qmp.side_effect = capture
        result = display_probe.track(emu,source,3)
        self.assertEqual(result['observed'],3)
        self.assertEqual(result['camera_below_40'],0)
        self.assertGreaterEqual(result['camera_median_ms']-result['median_ms'],49)
        self.assertIsNone(source.mark)

    @unittest.skipUnless(hasattr(os, 'mkfifo'), 'POSIX screenshot transport')
    def test_pipe_error(self):
        emu = Mock()
        emu.qmp.side_effect = RuntimeError('no display')
        with tempfile.TemporaryDirectory() as tmp, ThreadPoolExecutor(1) as pool:
            path = Path(tmp)/'frame'
            os.mkfifo(path)
            with self.assertRaisesRegex(RuntimeError,'no display'):
                display_probe.pipe_stamp(emu,pool,path)

    def test_report(self):
        row = dict(observed=32, marked=32, p95_ms=39, median_ms=18, dumps=50)
        report = dict(model='g2', accelerator='HVF', count=30, streams=True,
                      results={'iqp': row})
        old = dict(report, results={'iqp': dict(row, dumps=90)})
        self.assertEqual(dict(guestbench.compare(report,old))['iqp']['dumps'], -40)
        with self.assertRaises(ValueError):
            list(guestbench.compare(report,dict(old, model='g3')))
        self.assertFalse(list(guestbench.failures(report['results'],40,80)))
        self.assertEqual(len(list(guestbench.failures(report['results'],39,81))),2)

    def test_options(self):
        for kind, opts in [('avatar',['gain=1']),('analog',['mute=50','period=40']),
                           ('iqp',['antenna=4']),('iqp',['noise=-1']),('hdzero',['seed=0']),
                           ('iqp',['gain=1','gain=2']),('analog',['antenna=1'])]:
            with self.assertRaises(live.Trouble):
                hostdecode.channel_options(kind,opts)

    def test_stamps(self):
        with tempfile.TemporaryDirectory() as folder:
            path = Path(folder)/'frame.ppm'
            header = b'P6\n960 540\n255\n'
            frame = bytes(960*540*3)
            path.write_bytes(header + frame)
            self.assertIsNone(display_probe.read_stamp(path))
            for n in (0,1,37,127,255):
                path.write_bytes(header + display_probe.stamp(frame,960,540,(1920,1080),n))
                self.assertEqual(display_probe.read_stamp(path),n)

    def test_framing(self):
        stream = packet(0xb1,0,65535,123,b'')+packet(0x21,1,0)+packet(seq=3)
        self.assertEqual([(n,lost) for _,n,lost in send_iq.iqp_frames(io.BytesIO(stream))],
                         [(0,123),(1,0),(1,0)])
        self.assertEqual(self.decode(stream),0)
        for invalid in (b'IQP',packet(9),packet(4),packet(5),packet(1,65535),packet(3)):
            with self.assertRaises(ValueError):
                list(send_iq.iqp_frames(io.BytesIO(invalid)))
            self.assertEqual(self.decode(invalid),2)

    def test_absent_antenna(self):
        self.assertEqual(self.decode(packet(3,data=bytes(6)), 'antenna=1'),3)

    def decode(self, data, *options):
        return subprocess.run([hostdecode.DROID/'iq-rx','iqp',*options],
                              input=data,capture_output=True,timeout=5).returncode


if __name__ == '__main__':
    unittest.main()
