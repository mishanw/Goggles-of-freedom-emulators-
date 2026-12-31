"""Verify every RGB byte against FFmpeg CLI and reject malformed frame lengths."""
import pathlib
import struct
import subprocess
import sys
import tempfile

sys.path.insert(0, str(pathlib.Path(__file__).resolve().parents[1]))
import hostdecode as h

picture = h.BIN / 'picture'
with tempfile.TemporaryDirectory() as d:
    path = pathlib.Path(d) / 'signal.fiq'
    subprocess.run(h.generate('ascent', path), check=True, capture_output=True)
    units = subprocess.check_output([h.BIN / 'ascent-rx', path, '-', '--framed'],
                                    stderr=subprocess.DEVNULL)
    expected = subprocess.check_output(['ffmpeg', '-v', 'error', '-i', h.ROOT/'signals/ascent.hevc',
                                        '-vf', 'scale=960:540', '-pix_fmt', 'rgb24', '-f', 'rawvideo', '-'])
    actual = subprocess.check_output([picture], input=units)
    assert len(actual) == 12 * 960 * 540 * 3 and actual == expected
    for length in (0, 100, 2**32-1):
        assert subprocess.run([picture], input=struct.pack('=I', length)).returncode == 2
print('12 RGB frames matched, invalid lengths and truncated payload rejected')
