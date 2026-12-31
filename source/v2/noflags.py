"""Android 6's linker complains about newer flags in our own programs: this clears them."""
import struct, sys
for p in sys.argv[1:]:
    b = bytearray(open(p, 'rb').read()); po, = struct.unpack_from('<I', b, 28); pe, pn = struct.unpack_from('<HH', b, 42)
    for i in range(pn):
        t, off, _, _, sz = struct.unpack_from('<5I', b, po + i * pe)
        if t == 2:
            for a in range(off, off + sz, 8):
                k, v = struct.unpack_from('<II', b, a)
                if k == 0x6ffffffb: struct.pack_into('<I', b, a + 4, v & 1)
    open(p, 'wb').write(b)
