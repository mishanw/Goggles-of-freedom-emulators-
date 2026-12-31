# Flight instruments, camera and replay for G2 and G3

Use one live source at a time. Run commands from source/ (emulator/ in
a package). The guests use the existing live RGB disk. No USB device,
RF transmitter or connected aircraft is needed. These are simulations.

## Try the virtual drone and radio

Use a trusted separate [tgemu checkout](https://github.com/tinkerglass-org/tgemu).
Tested at [20e7c1d](https://github.com/tinkerglass-org/tgemu/tree/20e7c1d6050d23bc7c7b8243d2815a90b89328f9).
The bridge runs checkout code and uses its internal Python APIs. The
standins scenario worked on macOS with Python 3.15. Use Python 3.12+
on a POSIX host. Other scenarios need their own tgemu setup and builds.

1. Type `live flight udp 14550` in either emulator.
2. Run the following in a terminal. Use a fresh name for each recording.

```sh
python3 -I native/tg_link.py /path/to/tgemu --seconds 20 --check --record links.csv
python3 -I native/tg_link.py /path/to/tgemu --seconds 20 --record busy.csv \
  --set wifi_signal=-85 --set wifi_busy=50 --set wifi_seed=7 \
  --set 'wifi_stall_at=[2,600]' --set 'wifi_bursts=[0.5,300]'
```

The bridge starts tgemu's scripted flight, scheduled flight controller,
queue receiver, transmitter and plain radio stand-ins. It replaces the
home goggles sink, checks incoming CRSF frames and forwards instrument
values over loopback JSON. The telemetry display redraws at 30 Hz and
flags loss after 500 ms without an update. It holds the last values during
a gap. The indicator measures packet arrival, so delayed packets can look
fresh. Use `latency 60` to time display delivery or `live off` to stop.

`--check` adds four sequential interruptions after the requested duration.
The UART, air and Wi-Fi cuts should interrupt updates. The transmitter
bay cut leaves the upstream backpack feed running. The check validates
recovery and the set of cuts in the simulator log. Use clean stand-ins for
this test. Other scenarios and additional interference can change expectations.
The second command exercises [tgemu's Wi-Fi model](https://github.com/tinkerglass-org/tgemu/blob/main/docs/wifi.md).
Use `--scenario` and repeat `--set NAME=VALUE` for other installed parts.
USB board scenarios are excluded. The bridge's temporary run directory
is removed on normal exit. Only the requested CSV is exported.

## Replay and compare

Type `live flight replay /path/to/links.csv` to loop at the original packet
times with one second between runs. CSV columns are seconds since bridge
start, pitch/roll/yaw in radians, ground speed in m/s, altitude in metres,
volts and satellite count. No latitude or longitude is exported.

A trusted tgemu `work/replay/NAME.npz` from its Blackbox packer also works
with `live flight replay FILE.npz` when host Python has NumPy.
This path uses reconstructed orientation, ground speed and relative height.
Unavailable battery and satellite readings show dashes. It does not run
Betaflight SITL or ingest raw Blackbox files. CSV altitude can have a
different reference. Compare runs from the same source.

```sh
python3 -I native/flight.py links.csv busy.csv --html compare.html
```

Open the self-contained HTML locally. One or two recordings share time and
value axes. Blue and orange identify runs. Shading marks gaps over 500 ms
between updates. The report has no server or external assets.

## See the virtual camera

On the same POSIX host as a running tgemu scenario with a camera, type
`live flight camera /path/to/run/video` in the emulator. Use its **live**
video buffer, never a recording or an unrelated file. This needs FFmpeg.
The viewer writes the eight-byte viewer heartbeat into the shared header
to request JPEGs, checks the frame number before and after each read and
waits until the producer's presentation time. It uses the newest eligible
frame. Camera and instrument views are separate sources. For a camera
scenario running outside the bridge, use that scenario's own run folder.

## Reproduce the measurements

Use the source tree with prepared disks. Replace g2 and DISKS for G3.
The optional panel override only lasts inside the temporary guest.
The camera benchmark needs NumPy and the standalone tgemu camera executable.
It generates poses and a packed fixture locally.

```sh
python3 -I tests/flight_test.py
python3 -I native/flightbench.py g2 DISKS /path/to/tgemu --panel bin/g3panel
python3 -I native/camerabench.py g2 DISKS /path/to/camera --panel bin/g3panel
```

### G2 and G3 flight benchmarks

Apple Silicon Mac, QEMU HVF, Update 7, 1280×720, PR panel override.
Each cell gives **observed/requested markers · median / p95 ms**.
Timing starts at host RGB submission and ends at first QEMU framebuffer
observation. It includes screenshot polling and excludes simulation,
decoding, camera delay, UDP transit and physical monitor scanout.

| Workload | G2 | G3 |
|---|---|---|
| Stand-ins with link cuts | 180/180 · 16.01 / 17.60 | 179/180 · 16.96 / 20.70 |
| Wi-Fi −85 dBm, 50% busy, 600 ms stall | 118/120 · 16.77 / 27.42 | 120/120 · 16.79 / 19.06 |
| Recorded telemetry CSV | 120/120 · 18.17 / 21.01 | 120/120 · 18.49 / 22.03 |
| Synthetic packed flight | 99/120 · 17.56 / 31.62 | 107/120 · 16.80 / 37.31 |
| tgemu camera, generated poses | 100/100 · 16.63 / 20.95 | 100/100 · 15.86 / 21.17 |

Each model passed all four cut/recovery checks. The 12.68 s runs received
93 and 95 instrument updates respectively. Screenshots sampled the first
six seconds, covering the UART and air interruptions. The two-run HTML
reports took 2.13 and 1.91 ms to generate. A preliminary G3 run before
the cuts started observed 110/120 with 72.94 ms p95. These are short
runs with variable host load. Missing markers can hide slow frames.

The camera test used the upstream C renderer built locally with Apple Clang,
the bundled stb headers and a macOS compatibility shim for absolute
clock_nanosleep using relative nanosleep. It used a 40 ms simulated
presentation delay **before** RGB submission. Only the standalone renderer
was tested on macOS. Full Linux flight stacks, physical radios, real
Blackbox data and DJI's proprietary air link were outside these tests.
