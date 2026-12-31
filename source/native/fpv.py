"""Live tgemu camera and telemetry on the same RGB frame. SPDX-License-Identifier: MIT"""
from contextlib import ExitStack
import struct
import ctypes as c
from ctypes.util import find_library
import math
import socket
import time

from native import flight

WIDTH, HEIGHT = 768, 576
INK = b'\x0b\x14\x20'


class JPEG:
    """One decoder per stream. Only accept the camera's fixed output dimensions."""
    def __init__(self):
        path = find_library('turbojpeg')
        if not path:
            raise RuntimeError('Install libturbojpeg (brew install jpeg-turbo or libturbojpeg0)')
        lib = self.lib = c.CDLL(path)
        lib.tjInitDecompress.restype = c.c_void_p
        lib.tjDestroy.argtypes = [c.c_void_p]
        src = [c.c_void_p, c.c_char_p, c.c_ulong]
        lib.tjDecompressHeader3.argtypes = src + [c.POINTER(c.c_int)]*4
        lib.tjDecompress2.argtypes = src + [c.c_void_p] + [c.c_int]*5
        self.handle = lib.tjInitDecompress()
        if not self.handle:
            raise RuntimeError('Cannot initialize libturbojpeg')

    def close(self):
        self.lib.tjDestroy(self.handle)

    def decode(self, data):
        src = self.handle, data, len(data)
        w,h,sub,color = (c.c_int() for _ in range(4))
        if self.lib.tjDecompressHeader3(*src,w,h,sub,color) or (w.value,h.value) != (WIDTH,HEIGHT):
            raise ValueError('Expected a 768x576 camera JPEG')
        pixels = bytearray(WIDTH*HEIGHT*3)
        out = (c.c_ubyte*len(pixels)).from_buffer(pixels)
        # TJPF_RGB, tightly packed, fast chroma upsampling.
        if self.lib.tjDecompress2(*src,out,WIDTH,0,HEIGHT,0,256):
            raise ValueError('Cannot decode camera JPEG')
        return pixels


def overlay(frame, data, stale):
    """Inset the instruments below the guest status bar, preserving the view."""
    def text(x,y,s,color=flight.WHITE):
        width = len(s)*12+16
        for row in range(y-6,y+21):
            at = (row*WIDTH+x-9)*3
            frame[at:at+3*width] = INK*width
        flight.label(frame,x,y,s,color,WIDTH)

    top, bottom = 54, HEIGHT-36
    text(26,top,'SIM  LINK LOST' if stale else 'SIM  LINK OK',flight.AMBER if stale else flight.WHITE)
    if not stale:
        text(343,top,f'HDG {round(math.degrees(data["yaw"]))%360:03}')
        text(603,top,f'SATS {int(data["sats"])}')
        text(26,bottom,f'{data["speed"]:.1f} M/S')
        text(312,bottom,f'ALT {data["altitude"]:.0f} M')
        text(588,bottom,f'{data["volts"]:.1f} V')
        # Short bank bars, displaced vertically by pitch.
        a,b = math.sin(data['roll']),math.cos(data['roll'])
        mid = HEIGHT//2+round(max(-100,min(100,data['pitch']*150)))
        for sign in (-1,1):
            for i in range(35,74):
                x = WIDTH//2+round(sign*i*b)
                y = mid-round(sign*i*a)
                for row in (y-1,y,y+1):
                    at = (WIDTH*row+x-1)*3
                    frame[at:at+9] = flight.WHITE*3
    for y in range(HEIGHT//2-2,HEIGHT//2+3):
        at = (y*WIDTH+WIDTH//2-3)*3
        frame[at:at+21] = flight.AMBER*7
    return frame


PIXELS = WIDTH*HEIGHT*3
SLOT = 16+PIXELS
RAW_SIZE = 8+6*SLOT


def raw_frame(f, previous):
    # tgemu analog/native/live.h publishes newest only after the slot is complete.
    f.seek(4)
    seq = int.from_bytes(f.read(4),'little')
    if not seq or seq == previous:
        return previous,None
    at = 8+(seq%6)*SLOT
    f.seek(at)
    head = f.read(16)
    if len(head) != 16:
        return previous,None
    number,taken = struct.unpack('<I4xq',head)
    if number != seq:
        return previous,None
    pixels = bytearray(PIXELS)
    if f.readinto(pixels) != PIXELS:
        return previous,None
    f.seek(4)
    if int.from_bytes(f.read(4),'little') != seq:
        return previous,None
    return seq,(pixels,taken)


def run(live, arg, raw=False):
    port, _, path = arg.partition(' ')
    if not path or not port.isdecimal() or not 1 <= int(port) <= 65535:
        raise ValueError('Use live flight fpv PORT VIDEO_FILE')
    if not hasattr(time, 'clock_gettime_ns'):
        raise ValueError('Live camera requires the same POSIX host as tgemu')
    with socket.socket(type=socket.SOCK_DGRAM) as sock, ExitStack() as stack:
        if raw:
            f = stack.enter_context(open(path,'rb',buffering=0))
            if f.seek(0,2) != RAW_SIZE:
                raise ValueError('Expected a tgemu raw camera buffer')
        else:
            f = stack.enter_context(flight.video_file(path))
            decoder = JPEG()
            stack.callback(decoder.close)
        sock.bind(('127.0.0.1',int(port)))
        sock.setblocking(False)
        previous = heartbeat = 0
        data, last = None, -math.inf
        deadline = time.monotonic()+5
        while True:
            live.check()
            now = flight.camera_clock()
            if not raw and now >= heartbeat:
                f.seek(8)
                f.write(now.to_bytes(8,'little'))
                heartbeat = now+500000
            previous, item = raw_frame(f,previous) if raw else flight.camera_frame(f,previous,now,timed=True)
            data,last = flight.receive(sock,data,last)
            if item is None:
                if time.monotonic() > deadline:
                    raise RuntimeError('Camera stopped')
                live.wait(.001)
                continue
            deadline = time.monotonic()+5
            pixels,taken = item
            frame = pixels if raw else decoder.decode(pixels)
            stale = time.monotonic()-last > .5
            live.say('Flight telemetry lost' if stale else 'Flight telemetry active')
            overlay(frame,data,stale)
            # POSIX and Python monotonic epochs differ on macOS.
            origin = time.monotonic() - (flight.camera_clock()-taken)/1e6
            live.show(WIDTH,HEIGHT,frame,(1440,1080),origin=origin)
