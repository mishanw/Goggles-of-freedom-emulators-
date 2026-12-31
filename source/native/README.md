# Native Avatar and Ascent replay for G2 and G3

In the emulator console use `live avatar-pc` or `live ascent-pc`. Both use the
same host code before the G2/G3 live disk. `live avatar` and `live ascent`
still decode inside the goggles, to test a mod's decoder, whether or not the
native binaries are built. Mod menus still use their original paths.
No radio, USB device or guest decoder is required for native replay.

Append a filename for Avatar IQP, Ascent FIQ, or Open58 CS16 with JSON
metadata (first half second for CS16). This is offline decoding followed by
30 fps video replay. Use short clips. Avatar loads the capture into memory.
Generated and converted Avatar use a known 501 kHz offset. External IQP
uses auto-tuning, which took about 7 seconds on the same 477 ms fixture.
The offline Kookaburra build uses one thread to avoid macOS worker stack limits.

## Build and verify

Run from source/ on Apple Silicon or x86-64 Linux with a C++20 compiler,
Python 3 and FFmpeg. Checked on Ubuntu 24.04 with GCC 13 and FFmpeg 6.1.
For a fresh checkout, use the exact versions below. The Avatar adapter
extracts selected source ranges, so a different revision may be incompatible.
The Linux source bundle includes the adapters. Native binaries must be
built locally. The optional direct helper requires pkg-config and recent
FFmpeg development headers as described below.

```sh
mkdir -p native/deps
git clone https://github.com/bkleiner/tinkerglass-mod-fpvos.git native/deps/fpvos
git -C native/deps/fpvos checkout --detach d21180dc1d12a8bd574b7ac15671b378399fcbae
git clone https://github.com/lyrebird-fpv/kookaburra-fpv.git native/deps/kooka
git -C native/deps/kooka checkout --detach c9c5c5159b4a4b3cd9704863fe80de91da77d97b
sh native/build.sh
sh native/avatar.sh
sh native/picture.sh
python3 -I native/bench.py
python3 -I tests/native_replay.py
```

## Apple Silicon results

Median of seven timed processes after warmup. Includes process launch,
IQ reading, demodulation and HEVC output. Excludes generating IQ, CS16
conversion and video display. Every decoded frame matched the reference
via FFmpeg framemd5. These test cards are short and have clean signals.

| Signal | Duration | Median | Slowest | Speed | Frames |
|---|---:|---:|---:|---:|---:|
| Avatar QPSK | 476.9 ms | 148.8 ms | 238.5 ms | 3.21× | 27/27 |
| Ascent MCS 6 | 220 ms | 9.59 ms | 12.88 ms | 22.94× | 12/12 |

Separate queue test at 1280×720 measured 29.99 and 30.01 fps over
150 intervals following 30 warmup frames. First frames including signal
generation took 795 and 384 ms respectively. The queue was consumed by
a test sink. See below for separate continuous decoding measurements.

## Continuous IQ over TCP

Build both scripts above from source/. For either G2 or G3, type
`live iq avatar 5701` or `live iq ascent 5702` in the console. Connect a
trusted local producer to 127.0.0.1 on that port. Send a continuous byte
stream at the sample clock, with no TCP message framing.

* Avatar uses IQP1 format 9, packed 6+6 bits, 27 MS/s with the 501 kHz
  offset, 16-byte header then three bytes per pair of complex samples.
* Ascent uses 65536-byte FIQ slots, one per millisecond at 15.36 MS/s.

One sender at a time. Disconnect to reset decoder state or use `live off`.
The host sends RGB at 960×540 to the live disk and retains only the newest
picture. No guest mod, USB radio or tuner is involved. Use a trusted sender
on a single-user machine. The local TCP listener has no authentication.
When IQ or receiver video stops producing pictures for 500 ms, the LIVE
disk clears the stale image on its next poll. Type `live` for picture age,
disk read rate and the count of unread frames replaced by newer ones.
No samples are invented to bridge a gap. Bench use only.

Run `python3 -I native/streambench.py 60` for the paced loopback test.
The sender repeats generated signals at their native sample rate. A TCP
NBD client reads the same header and RGB payload as the guest. Every
97th RGB byte contributes to a frame fingerprint for matching the test card.
Marker latency starts at the first IQ write in each repeat after warmup
and ends when the matching first picture arrives in full at the NBD client.
This includes sample collection, native DSP, FFmpeg and live disk transfer.
It excludes physical RF, guest scheduling, rendering and panel scanout.

| Apple Silicon | IQ time | All frames | Steady frames | Median | p95 | First picture |
|---|---:|---:|---:|---:|---:|---:|
| Avatar | 27.94 s | 1616/1620 | 1538/1539 | 65.8 ms | 69.1 ms | 120.5 ms |
| Ascent | 13.20 s | 720/720 | 684/684 | 75.6 ms | 76.9 ms | 74.8 ms |

59 markers per signal. Steady counts omit two startup periods and the
last period. Avatar uses the upstream 65-burst loop splice. Ascent restarts
its receiver when slot numbers wrap at each fixture boundary. Results are
shared host-path measurements, not separate hardware or guest benchmarks.

## Direct HEVC delivery

Rebuild both receiver scripts, then run `sh native/picture.sh` from source/.
Requires pkg-config and development headers for libavcodec, libavutil and
libswscale (tested with FFmpeg 9.1 and 6.1).
The picture executable enables this path automatically. Without it the
original FFmpeg CLI path remains available. Native executables stay local.

The receivers prepend a native-endian uint32 length to each complete
access unit on the local pipe. The helper passes each packet straight to
libavcodec with one decoding thread and low delay, scales through libswscale
and flushes RGB immediately. This avoids demux probing and waiting for the
next HEVC start code. The TCP IQ format and guest disk protocol are unchanged.

Run `python3 -I tests/direct_picture.py` for byte comparison of all 12 Ascent
RGB pictures with the CLI reference and validation of bad packet lengths.
Run `python3 -I native/streambench.py 60 --short-preamble` for both original
fixtures followed by a separate Ascent transmitter experiment.

| Input | Previous median | Direct median | Direct p95 | First picture | Steady frames | All frames |
|---|---:|---:|---:|---:|---:|---:|
| Avatar | 65.8 ms | 35.8 ms | 39.1 ms | 89.4 ms | 1539/1539 | 1616/1620 |
| Ascent | 75.6 ms | 55.7 ms | 57.9 ms | 54.6 ms | 684/684 | 720/720 |
| Ascent with two empty bursts | — | 33.1 ms | 34.3 ms | 31.7 ms | 684/684 | 720/720 |

Each row includes 59 repeat markers and measures to the NBD client, before
guest rendering. All received pictures matched sampled reference fingerprints.
The original Ascent generator sends six empty bursts. The first picture
requires over 4,500 bytes and each burst holds 2,252 bytes, so even the
start of the third payload burst falls beyond 40 ms. From the first slot
containing video-bearing IQ (slot 34) the median was 21.7 ms. The optional
two-burst variant reaches that slot at 12 ms, with 21.0 ms median thereafter.
The variant changes only the synthetic sender and does not imply a speedup
on an external transmitter. No startup or physical display guarantee is implied.

For HDZero and analog, see [native CS16 streaming](CS16.md).

## Licences

`stream.cpp` and `iq.cpp` are GPL-2.0-only, because they are built with the code
of Kookaburra and fpvDROID. `ascent-rx` and `ascent-tx` are built with fpvOS code
and are AGPL-3.0-or-later. The optional [tgemu bridge](FLIGHT.md) `tg_link.py` is AGPL-3.0-or-later. The other files here are MIT. The binaries you build
carry the licences of the code in them. The texts are in
`signals/LICENSE-GPL-2.0.txt` and `LICENSE-AGPL-3.0.txt`.
