# Black Hole Recorder 0.2.0

**Emulator only, never run on real goggles. Effect on picture, heat and free memory unknown. A Tinkerglass install is permanent. Don't fly with it.**

A Tinkerglass mod for DJI Goggles 3, firmware 01.00.1600. It runs in the background and draws nothing. It copies battery, fan and DJI's four temperature groups out of DJI's system log, no serial numbers or IDs. New in 0.2: it takes the strength of the four receivers and short raw looks from a mod that has the radio. **No mod hands them in yet.** How to: `FOR-MOD-AUTHORS.md`.

- `/tmp/black-hole/latest.csv`: newest value of each reading, once a second, in RAM. If its `t_ms` is more than 3 s behind CLOCK_BOOTTIME, the recorder is not running.
- `/data/tinkerglass/data/black_hole/rec_000001.csv` and so on: every value. Up to 20 files of about 8 MB, then the oldest goes.
- SD card, `BlackHole/<session>/`: raw looks, if turned on. 1 GB of the card stays free.
- Settings: Record (Off by default, With everything, Only what I pick: DJI video, Analog) and Raw signal looks (off by default). Kookaburra is not recognised and counts as DJI video, so use With everything.
- DJI's temperature groups are not the amplifiers. What each one measures is not confirmed.

`tinkerglass-mod.zip` is the build (Android NDK r27c, Tinkerglass 0.5.0 sources), `source/` its full source; to build it yourself, see "Local mod checkouts" in Tinkerglass's docs/dev.md: https://github.com/tinkerglass-org/tinkerglass
Computer tests (Linux, gcc, about 90 s; as root also the SD card cases): `python3 test/test_recorder.py <tinkerglass>/device/sdk`

Licence: AGPL-3.0-or-later, see `LICENSE.AGPL-3.0` and `TINKERGLASS-NOTICE.txt`; `black_hole_client.h` is MIT. How it reads the log follows OpenOFDM's `batlog.c`.
