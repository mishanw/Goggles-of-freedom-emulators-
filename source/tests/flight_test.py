"""Offline G2/G3 flight source and dashboard tests."""
import io
import math
from pathlib import Path
import struct
import sys
import tempfile
import unittest

sys.path.insert(0,str(Path(__file__).resolve().parents[1]))
from native import flight, fpv


class FlightTests(unittest.TestCase):
    def test_instruments(self):
        data = dict.fromkeys(flight.FIELDS, 0.)
        level = flight.picture(data,False)
        self.assertEqual(len(level),640*360*3)
        self.assertNotEqual(level,flight.picture(data,True))
        for roll in (1.5,math.pi,-1.5):
            tilted = flight.picture(dict(data,roll=roll,pitch=.1),False)
            self.assertEqual(len(level),len(tilted))
            self.assertNotEqual(level,tilted)
        with self.assertRaises(ValueError):
            flight.values(dict(data,altitude=float('nan')))

    def test_overlay(self):
        data = dict.fromkeys(flight.FIELDS,0.)
        data.update(speed=12.3,volts=16.4,altitude=125,sats=8)
        view = bytearray([88])*fpv.PIXELS
        fresh = fpv.overlay(view.copy(),data,False)
        lost = fpv.overlay(view.copy(),data,True)
        self.assertEqual(len(fresh),len(view))
        self.assertEqual(len(lost),len(view))
        self.assertEqual(lost,fpv.overlay(view.copy(),None,True))
        self.assertNotEqual(fresh,lost)
        # Film is retained across the middle of the picture, outside the reticle.
        at = 180*fpv.WIDTH*3
        self.assertEqual(view[at:at+768],fresh[at:at+768])
        self.assertNotEqual(fresh,fpv.overlay(view.copy(),dict(data,roll=1.2),False))

    def test_raw(self):
        seq, taken = 7, 912345678
        buf = bytearray(fpv.RAW_SIZE)
        at = 8 + fpv.SLOT
        struct.pack_into('<I',buf,4,seq)
        struct.pack_into('<I4xq',buf,at,seq,taken)
        buf[at+16] = 99
        number, (pixels,t) = fpv.raw_frame(io.BytesIO(buf),6)
        self.assertEqual((number,t,len(pixels),pixels[0]),(seq,taken,fpv.PIXELS,99))
        self.assertEqual(fpv.raw_frame(io.BytesIO(buf),seq),(seq,None))
        self.assertEqual(fpv.raw_frame(io.BytesIO(buf[:at+24]),6),(6,None))
        struct.pack_into('<I',buf,at,1)
        self.assertEqual(fpv.raw_frame(io.BytesIO(buf),6),(6,None))

    def test_camera(self):
        buf = bytearray(24+3*262208)
        struct.pack_into('<4sI',buf,0,b'VDEO',2)
        for i in (1,2):
            offset = 24+i*262208
            struct.pack_into('<IIqq',buf,offset,i,2,0,100*i)
            buf[offset+60:offset+62] = bytes([i,i])
        self.assertEqual(flight.camera_frame(io.BytesIO(buf),0,150),(1,b'\x01\x01'))
        self.assertEqual(flight.camera_frame(io.BytesIO(buf),0,150,timed=True),(1,(b'\x01\x01',0)))
        self.assertEqual(flight.camera_frame(io.BytesIO(buf),1,150),(1,None))
        self.assertEqual(flight.camera_frame(io.BytesIO(buf),1,200),(2,b'\x02\x02'))
        struct.pack_into('<I',buf,24+2*262208+4,262145)
        self.assertEqual(flight.camera_frame(io.BytesIO(buf),1,200),(1,None))

    def test_csv(self):
        with tempfile.TemporaryDirectory() as folder:
            path = Path(folder)/'a&b.csv'
            header = 'seconds,'+','.join(flight.FIELDS)+'\n'
            row = ',0,0,0,2,3,4,5\n'
            path.write_text(header+'0'+row+'1'+row)
            seq = flight.replay(path)
            self.assertEqual([next(seq)[0] for _ in range(4)],[0,1,2,0])
            page = ''.join(flight.dashboard([path,path]))
            self.assertIn('a&amp;b',page)
            self.assertIn('1 gaps',page)
            self.assertEqual(page.count('<path '),14)
            path.write_text(header+'1'+row+'0'+row)
            with self.assertRaises(ValueError):
                list(flight.records(path))

    def test_packed(self):
        try:
            import numpy as np
        except ImportError:
            self.skipTest('optional NumPy')
        with tempfile.TemporaryDirectory() as folder:
            path = Path(folder)/'flight.npz'
            np.savez(path,t=[0.,1.],true=[[1,0,0,0],[.5,.5,.5,.5]],
                     pos=[[0,0,0],[2,3,4]],vel=[[0,0,0],[3,4,1]])
            (_,first),(_,last) = flight.records(path)
            self.assertEqual(first['roll'],0)
            self.assertAlmostEqual(last['yaw'],-math.pi/2)
            self.assertEqual((last['speed'],last['altitude']),(5,4))


if __name__ == '__main__':
    unittest.main()
