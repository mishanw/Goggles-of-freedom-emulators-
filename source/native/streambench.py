"""Paced IQ via TCP through native decoder and FFmpeg to a guest-style NBD reader."""
import hashlib, pathlib, socket, statistics, struct, subprocess, sys, tempfile, threading, time
sys.path.insert(0, str(pathlib.Path(__file__).resolve().parents[1]))
import hostdecode as h
import live

clock = time.monotonic
size = 960 * 540 * 3


def digest(data):
    return hashlib.blake2s(data[::97], digest_size=12).digest()


def reader(port, frames, done, fingerprint=digest):
    with socket.create_connection(('127.0.0.1', port), timeout=5) as s, s.makefile('rb') as f:
        assert f.read(18).startswith(b'NBDMAGIC')
        s.sendall(struct.pack('>I8sII', 3, b'IHAVEOPT', 7, 6) + bytes(6))
        f.read(52)

        def read(at, n):
            s.sendall(struct.pack('>IHHQQI', 0x25609513, 0, 0, 1, at, n))
            assert f.read(16) == struct.pack('>IIQ', 0x67446698, 0, 1)
            return f.read(n)

        while not done.is_set():
            header = struct.unpack_from('<8I', read(0, 4096))
            if header[1] == 1:
                assert header[6] == header[2]*header[3]*3 <= 1920*1080*3
                data = read(1 << 20, header[6])
                frames.append((clock(), fingerprint(data)))


def bench(kind, repeats, short=False):
    with tempfile.TemporaryDirectory() as d:
        path = pathlib.Path(d) / 'test'
        cmd = h.generate(kind, path)
        if short:
            cmd.append("--short-preamble")
        subprocess.run(cmd, check=True, capture_output=True)
        data = path.read_bytes()
    ref = subprocess.check_output(['ffmpeg','-v','error','-i',h.ROOT/'signals'/(kind+'.hevc'),
                                   '-vf','scale=960:540','-pix_fmt','rgb24','-f','rawvideo','-'])
    hashes = [digest(ref[i:i+size]) for i in range(0,len(ref),size)]
    if kind == 'avatar':
        # Upstream replay splice: align the 65 burst cadence across the wrap.
        stride, dt = 32752, 21824/27e6
        data = bytearray(data[stride:577*stride])
        struct.pack_into('<I', data, 12, 538)
    else:
        stride, dt = 65536, .001
    period = len(data)//stride*dt + (538/27e6 if kind == 'avatar' else 0)
    frames, starts, payload = [], [], []
    done = threading.Event()
    emu = type('Guest', (), {})()
    source = live.Live(emu)
    thread = threading.Thread(target=reader,args=(emu.live,frames,done))
    thread.start()
    try:
        with socket.socket() as probe:
            probe.bind(('127.0.0.1',0))
            addr = probe.getsockname()
        source.start(f'iq {kind} {addr[1]}')
        for _ in range(50):
            try:
                client = socket.create_connection(addr, timeout=5)
                break
            except ConnectionRefusedError:
                time.sleep(.02)
        else:
            raise RuntimeError('No IQ listener')
        with client:
            client.setsockopt(socket.IPPROTO_TCP,socket.TCP_NODELAY,1)
            start = clock()
            for k in range(repeats):
                for i in range(0,len(data),stride):
                    deadline = start+k*period+(i//stride)*dt
                    time.sleep(max(0,deadline-clock()))
                    if i == 0: starts.append(clock())
                    if kind == "ascent" and i == (12 if short else 34)*stride:
                        payload.append(clock())
                    client.sendall(data[i:i+stride])
            elapsed = clock()-start
        time.sleep(.7)
    finally:
        done.set()
        thread.join(2)
        source.close()
    ids = [(t, hashes.index(d) if d in hashes else -1) for t,d in frames]
    print(kind + (' short preamble' if short else ''), 'duration',round(elapsed,3),'expected',repeats*len(hashes),'received',len(ids),
          'matched',sum(i>=0 for t,i in ids),'first',round(1000*(ids[0][0]-start),1))
    print("steady frames",sum(starts[2]<=t<starts[-1] for t,i in ids), "of", (repeats-3)*len(hashes))
    delays = [1000*(t-s) for s in starts[1:] for t,i in ids if i==0 and s<=t<s+period]
    if delays:
        print('marker count',len(delays),'median ms',statistics.median(delays),
              'p95',statistics.quantiles(delays,n=20,method='inclusive')[18] if len(delays)>1 else '-')
    if kind == "ascent" and delays:
        # The first data burst begins in slot 34 (or 12 with two empty bursts).
        # Include its repeated prefix. Slots are written in 1 ms chunks.
        payload_delays = [1000*(t-p) for s,p in zip(starts[1:],payload[1:])
                          for t,i in ids if i==0 and s<=t<s+period]
        print("first data slot to picture, median ms", statistics.median(payload_delays))
    assert len(delays) >= (repeats-1)*.9 and all(i>=0 for t,i in ids)


if __name__ == "__main__":
    if len(sys.argv) > 1 and int(sys.argv[1]) < 4:
        raise SystemExit("At least four repeats required")
    for kind in h.FORMATS:
        bench(kind,int(sys.argv[1]) if len(sys.argv)>1 else 20)
    if "--short-preamble" in sys.argv:
        bench("ascent", int(sys.argv[1]), True)
