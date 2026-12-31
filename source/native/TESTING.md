# Display timing, recorded analog IQ and signal tests on G2 and G3

## Observe the guest display

Type `latency 30` at the emulator prompt. The count can be 2–200.
With `live off` the command displays a warmup card, then sends one numbered
960×540 card at a time. Close menus and mods that cover the picture first.
With a flight, host IQ, receiver, file or -pc source running, it marks
the next pictures with two small bands. The bands include a frame number
and its complement. Normal playback has no bands or screenshot polling.

Timing starts when the host submits an RGB picture and ends when a QEMU
screen dump shows its number. PPM files are temporary and local. The result
includes polling and screenshot overhead. It excludes IQ decoding and
physical monitor scanout. An unobserved number can mean a replaced frame,
a covered picture or a missed poll. Medians and p95 describe observed markers
only. The idle test waits for each card, so it measures a different workload
from a continuous stream. Inspired by [tgemu's pixel checks](https://github.com/tinkerglass-org/tgemu/blob/main/docs/display.md).

For [combined FPV views](FLIGHT.md), the probe also tracks camera capture
to first framebuffer observation. POSIX builds pass the PPM through a local
named pipe, avoiding a full screenshot file on disk. This still costs a
screen capture and a full pixel transfer. `capture_ms` includes reading the
marker. Use `camera_below_40` alongside the observed and requested counts.

## Analog recordings

Build or rebuild iq-rx following [CS16.md](CS16.md). In the emulator type
`live iq iqp 5706`. In a second terminal from source/ (emulator/ in the Mac
package), run `python3 -I native/send_iq.py 5706 recording.iqp`. Only use
trusted files and local senders. This plays once at the recording's sample
clock. The decoder listens for the next connection after EOF. Use
`live off` to stop it.

The input is a compact 15.36 MS/s analog IQP1 stream. Each 16-byte header
is followed by the recorded samples and any format prelude. There is no
padding between packets. See the [Analog mod header](https://github.com/tinkerglass-org/tinkerglass-mod-analog/blob/main/view/iq_pack.h)
and [tgemu recording reader](https://github.com/tinkerglass-org/tgemu/blob/main/analog/iq.py).
The native adapter linearly interpolates to 20 MS/s for fpvDROID and reports
sample loss or unannounced sequence gaps to the decoder. It does not recover
missing samples. Phase-only formats reconstruct unit phasors. Amplitudes
are normalized for viewing and are not calibrated RF measurements.

| Format | Input |
|---|---|
| PHASE8 | One phase byte per sample |
| IQ44 | Two signed four-bit components |
| PH8X2 | Select antenna slot 0 or 1 after a four-byte prelude |
| IQ8X4 | Select slot 0–3 of four interleaved signed IQ pairs |
| IQ8_MRC4 | One already combined signed IQ pair after a 16-byte prelude |

Selection defaults to slot 0. For example, `live iq iqp 5706 inset antenna=1`.
This selects one recorded channel, with no new diversity combining.
Avatar IQP files use their existing separate mode.

## Repeatable degradation

The native analog, iqp, hdzero and hdzero-narrow receivers accept optional
key=value arguments after the port and optional analog layout. None are
required. The clean path leaves samples unchanged.

```
live iq analog 5705 4:3 gain=75 noise=1 seed=7
live iq hdzero 5703 mute=40 period=250
live iq iqp 5706 antenna=0 gain=80 noise=2
```

- gain is a linear amplitude percentage, 0–100 (default 100).
- noise adds independent uniform noise to I and Q. Its peak is 0–100%
  of signed full scale (default 0). seed is 1–2147483647 (default 1).
- mute zeros the signal during the final N milliseconds of each period,
  before adding noise. Default 0, period 1000 ms. Period is 1–60000 ms
  and mute cannot exceed it. Sample timing is preserved.

The controls simulate receiver conditions in software. They do not set
radio power, model distance, or change Avatar and Ascent framing.

## Reproduce the benchmarks

Use NumPy for signal generation and QEMU for guest tests. Supply each
model's own prepared disks directory from its first start. Each test boots
a temporary copy. The guest benchmark uses a headless 1280×720 framebuffer.

```sh
python3 -I tests/channel.py
python3 -I native/channelbench.py
python3 -I native/guestbench.py g2 /path/to/g2/disks --streams
python3 -I native/guestbench.py g3 /path/to/g3/disks --streams
```

### Compare panel builds and check a latency budget

The panel normally waits up to 15 ms for input. For 100 ms after each live
RGB update it uses a 1 ms timeout, trading more guest wakeups for faster
presentation. Slow mode retains its original timeout. Rebuild the system
image with the new bin/g3panel for regular use. To try it on existing
images, use the following commands from source/ with each model's own disks.

```sh
python3 -I native/guestbench.py g2 DISKS --streams --save stock.json
python3 -I native/guestbench.py g2 DISKS --streams --panel bin/g3panel \
  --save candidate.json --compare stock.json --p95-below 40 --min-coverage 80
```

The optional panel runs only in a disposable emulator. The benchmark
checks the running executable against the supplied file. Use a trusted
Android arm64 build. Both commands use the same host sampler.
Inspired by [tgemu's run comparisons and checks](https://github.com/tinkerglass-org/tgemu),
the report shows candidate minus baseline for matching models, acceleration,
card counts and stream settings. Either optional budget can fail the command
after the JSON is written. Coverage uses all requested pictures, including
any the source never produced. The p95 limit is exclusive.

During live measurement, the sampler waits for the next submission once
the newest marker is visible. It spaces repeated captures by at least
11 ms including QMP time. Each dump still transfers a whole PPM.
`capture_ms` sums wall time capturing screenshots and reading the stamps.

In a separate before/after replay without idle cards on the same Mac,
the six live tests together used 411 → 325 dumps and 4.76 → 2.61 seconds
in QMP. Observations increased from 174 to 203 of 240. Both the panel
and sampler changed. Host contention varies between runs.

### Two fresh boots per model with the updated panel

Apple Silicon HVF, Update 7, 1280×720. Cells show markers observed,
median / p95 ms from host RGB submission to QEMU screenshot. These short
synthetic tests exclude decoding and physical display scanout.

| Model and source | Run 1 | Run 2 |
|---|---|---|
| G2 idle | 30/30 · 19.16 / 25.28 | 30/30 · 20.13 / 64.58 |
| G2 iqp | 38/40 · 16.48 / 23.40 | 37/40 · 14.03 / 20.02 |
| G2 analog | 38/40 · 13.89 / 20.76 | 40/40 · 13.69 / 19.52 |
| G2 hdzero | 35/40 · 16.76 / 27.50 | 36/40 · 15.21 / 29.42 |
| G3 idle | 30/30 · 24.18 / 33.09 | 30/30 · 13.38 / 15.10 |
| G3 iqp | 38/40 · 18.74 / 23.46 | 40/40 · 14.10 / 22.08 |
| G3 analog | 37/40 · 15.79 / 49.83 | 37/40 · 15.17 / 42.55 |
| G3 hdzero | 38/40 · 18.76 / 43.90 | 38/40 · 13.48 / 17.53 |

All twelve live medians were below 40 ms. Nine live p95s were below
40 ms. G3 analog exceeded that limit twice and G3 HDZero once. Keep
coverage alongside latency when comparing builds.

### Earlier guest measurements on Apple Silicon, HVF, Update 7

Each cell gives observed/requested markers and median / p95 in milliseconds.
The continuous tests mark the first 40 decoded pictures of a one-second
synthetic input. Screenshot polling can perturb the guest.

| RGB submission to first framebuffer observation | G2 | G3 |
|---|---|---|
| Idle cards | 30/30 · 41.81 / 66.21 | 30/30 · 26.35 / 39.93 |
| PHASE8 | 32/40 · 39.22 / 63.00 | 35/40 · 24.65 / 46.54 |
| NTSC gain 75%, noise 1%, seed 7 | 26/40 · 42.79 / 78.45 | 33/40 · 36.23 / 57.33 |
| HDZero mute 40 ms every 250 ms | 34/40 · 43.27 / 57.83 | 29/40 · 50.92 / 68.61 |

Results vary with host load. An earlier idle run gave medians of 28.81 ms
and 23.76 ms. An earlier G3 HDZero run observed only 10/40 at 109.7 ms median.
These short runs are diagnostics, not guaranteed performance.

### Separate host measurements

The generator converts one NTSC test card to PHASE8 and repacks that phase
stream into four additional formats. Only the selected antenna carries video.
Each paced run matched 55/55 offline picture fingerprints. Times below run
from the first source-field packet write to the complete RGB read by an NBD
test client, excluding ten warmup pictures. They do not include QEMU.
Offline speed includes fingerprinting.

| Input | Offline × real time | Median / p95 ms |
|---|---:|---:|
| PHASE8 | 9.94 | 18.81 / 21.38 |
| IQ44 | 7.00 | 18.89 / 19.95 |
| PH8X2 slot 1 | 5.65 | 18.01 / 19.87 |
| IQ8X4 slot 3 | 9.59 | 18.18 / 19.69 |
| IQ8_MRC4 | 10.54 | 19.08 / 20.31 |

For one-second CS16 inputs, gain 75% plus 1% noise produced 56 analog
fields and 59 HDZero frames, the same counts as clean input. Muting 40 ms
every 250 ms produced 56 and 48 respectively. Picture content changed even
when counts did not. Repeated offline decodes with the same settings and
paced live disk reads matched their impaired references. These tests used
synthetic signals, not physical receivers or real multi-antenna captures.
