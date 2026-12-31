"""Run from source with python3 -I native/bench.py."""
import pathlib, statistics, subprocess, sys, tempfile, time
sys.path.insert(0, str(pathlib.Path(__file__).resolve().parents[1]))
import hostdecode as h


def frames(path):
    data = subprocess.check_output(['ffmpeg','-v','error','-i',path,'-f','framemd5','-'])
    return [line.split(b',')[-1] for line in data.splitlines() if not line.startswith(b'#')]


with tempfile.TemporaryDirectory() as d:
    for kind, ext in h.FORMATS.items():
        src = pathlib.Path(d) / ('test' + ext)
        out = pathlib.Path(d) / 'out.hevc'
        subprocess.run(h.generate(kind, src), check=True, capture_output=True)
        duration = src.stat().st_size * (21824 / 32752 / 27e6 if kind == 'avatar' else .001 / 65536)
        ref = frames(h.ROOT / 'signals' / (kind + '.hevc'))
        samples = []
        for i in range(8):
            out.unlink(missing_ok=True)
            start = time.perf_counter()
            subprocess.run(h.decoder(kind, src, out, True), capture_output=True, check=True)
            samples.append(time.perf_counter() - start)
            assert ref and frames(out) == ref
        med = statistics.median(samples[1:])
        print(kind, len(ref), 'frames', duration, 'seconds, median', med, 'x realtime', duration/med, 'worst', max(samples[1:]))
