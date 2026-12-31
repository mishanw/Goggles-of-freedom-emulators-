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

## Combined camera and telemetry

For a low-latency view, start the drone, radio and standalone camera
together in one terminal. Give each run new file names. Use a trusted
local checkout and its own camera executable. The command runs until the
specified time or Ctrl-C. Use the same POSIX computer for both processes.

If the checkout has no camera executable, compile the standalone renderer
with `sh native/build_tg_camera.sh /path/to/tgemu /path/to/camera`.
On macOS this needs Apple Clang and Homebrew libomp. On Linux use GCC
with OpenMP. The helper uses tgemu's sources in place and creates one
local executable. See tgemu's AGPL licence before redistributing it.

For live raw preview on busy hosts, pass `--latest` before the two paths.
This compiles a temporary copy with a scheduling change. If the renderer
is at least one 20 ms capture behind, it skips whole overdue periods
before requesting the next pose. It keeps the 50 Hz grid and records the
actual selected capture time. This trades frames for freshness during
overload. It leaves the checkout and the JPEG-only schedule unchanged.
The helper stops if the expected tgemu source line has changed.

To match the camera resolution, set `fpv_native = yes` in settings.txt
before boot or use `--fpv-native` with g3emu.py. The window is 1280×576
including the button strip. With `--no-window` it is 1024×576.
`--big` takes precedence. This is optional and leaves the defaults alone.

```sh
python3 -I native/tg_link.py /path/to/tgemu --seconds 120 --port 14550 \
  --camera /path/to/camera --video /tmp/tg-video --raw /tmp/tg-raw \
  --set flight=tour --set wait=0 --set wifi_busy=50
```

In either emulator type `live flight fpv-raw 14550 /tmp/tg-raw`. The overlay
shows simulated link status, heading, satellites, ground speed, altitude,
battery voltage, pitch and bank. The center dot stays fixed. Numeric
readings and attitude bars disappear when telemetry stops for half a
second. Video continues. `live` reports the guest's recent pull rate.
`latency 150` temporarily marks frames. `live off` closes the viewer.

The renderer receives the same simulated poses as the flight controller.
The OSD uses the latest received telemetry, so Wi-Fi stalls can leave the
instruments behind the camera. The receiver checks arrival time, which
cannot detect an old measurement inside a newly delivered packet. These
are host overlays in the RGB video plane. Mods do not receive CRSF from it.

| View | Producer | Timing |
|---|---|---|
| `live flight fpv-raw PORT RAW_FILE` | `--camera EXE --video FILE --raw RAW_FILE` | Up to 50 fps RGB before tgemu's video delay and freezes. No JPEG dependency. |
| `live flight fpv PORT FILE` | `--camera EXE --video FILE` | Up to 25 fps JPEG with the simulated link. The default delay is 40 ms. Add `--set video_delay=0` to remove only that delay. |

Raw mode changes the renderer's freeze behavior. Omit `--raw` when
testing simulated freezes. The JPEG OSD needs libturbojpeg on the host
(Homebrew jpeg-turbo or Debian libturbojpeg0). The viewer writes a
heartbeat only for JPEG. Both modes check the slot again after copying.
Use the external camera with scenarios without a bundled camera part.
The files remain on disk after the bridge exits. Only point these commands
at live tgemu buffers.

### Combined-view test

```sh
python3 -I native/fpvbench.py g2 DISKS TGEMU CAMERA --panel bin/g3panel
python3 -I native/fpvbench.py g3 DISKS TGEMU CAMERA --panel bin/g3panel --fpv-native \
  --delays -1 -1 -1 --require-40
```

The default sweep tests JPEG at 40 and 0 ms, then three raw trials.
Use `--shots DIR` to save one unmarked PPM after each measurement.
`--require-40` fails for any trial with camera p95 at or above 40 ms or
fewer than 95% of requested markers seen. It also checks telemetry recovery.
Timing starts three seconds after first telemetry on a moving tour with
50% busy Wi-Fi at −85 dBm and a 600 ms stall at 4.5 seconds. The camera
uses four OpenMP threads and passive waits by default. Override these
with OMP_NUM_THREADS and OMP_WAIT_POLICY.

The camera clock starts at the renderer's middle-row capture timestamp
and includes rendering, any simulated delay or freezes, host processing,
OSD and guest display delivery. RGB timing starts after compositing.
Both end when the QEMU screen dump first shows the marker and include
probe overhead. The probe waits 5 ms after FPV submission before its
first dump to avoid competing with the initial transfer. The PPM stream
travels through a named pipe so the probe does not write a framebuffer
file for each poll. Physical monitor
scanout and telemetry age are outside these measurements.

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
frame. This camera-only mode omits the OSD. For a camera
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
### Combined FPV results

Apple Silicon, HVF, Update 7 disks, PR panel, 1280×576 with button strip.
These moving trials used the optional `--latest` camera build and raw view.
Times include the camera renderer, telemetry overlay and the screenshot probe.
Each trial marked 150 frames. FPS measures recent guest pulls.

| Model · trial | Observed | Under 40 ms | Camera median / p95 / max ms | RGB p95 ms | FPS |
|---|---:|---:|---|---:|---:|
| g2 · 0 | 149 | 147 | 26.25 / 31.41 / 121.65 | 9.96 | 49.98 |
| g2 · 1 | 150 | 150 | 29.94 / 32.1 / 33.98 | 9.76 | 49.85 |
| g2 · 2 | 150 | 150 | 26.51 / 28.29 / 36.4 | 9.88 | 50.28 |
| g3 · 0 | 150 | 149 | 27.54 / 29.7 / 46.79 | 10.09 | 49.98 |
| g3 · 1 | 150 | 150 | 27.26 / 28.69 / 30.91 | 9.84 | 49.98 |
| g3 · 2 | 150 | 149 | 26.71 / 31.29 / 89.71 | 9.94 | 50.02 |

These short tests measure observed markers. A missed marker has unknown latency.
Host load varied substantially. Earlier runs under heavy contention missed
the target, including a G2 raw trial at 1280×720 with 78/150 observations
and 546.24 ms camera p95. A change in host load can affect the results as
much as a change in code. The simulated JPEG link with its default 40 ms
delay cannot meet a 40 ms total budget.

The source tree contains `native/FPV_RESULTS.csv` with all trial summaries.
The scripted trials initially sampled on the ground. Tour trials fly from
takeoff. File and pipe refer to screenshot transport. Native adds the
576-line display. Latest includes the renderer scheduling change and the
final screenshot reader. Two earlier G3 native trials marked
`invalid-pipe-stall` waited on a missed FIFO end-of-file signal. They
are probe failures, excluded from the timing comparison. The final reader
uses a separate completion pipe.

After shortening the button-strip labels, one further run per guest
(`tour-labels`) observed all 150/150 frames below 40 ms on each model.
Camera median / p95 / max was 27.40 / 28.53 / 30.07 ms for G2 and
26.38 / 28.08 / 30.41 ms for G3. Both ran at approximately 50 fps.
