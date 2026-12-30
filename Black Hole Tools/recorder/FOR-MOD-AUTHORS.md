# Recording your antennas with the Black Hole Recorder

For authors of Goggles 3 mods that use the radio themselves. The recorder is a separate background program. Your mod hands it four numbers about 20 times a second, and it writes them to a file with a clock, next to battery, fan and temperatures. If you also want the raw signal, it can save short looks at all four antennas to the SD card.

What you do with the recordings is up to you.

**State, 2026-12-30:** version 0.2.0. Tested on a computer and in a goggles emulator, with a made-up radio. It has never run on real goggles, and no mod hands anything in yet. Its effect on the picture and on heat is unknown.

## 1. Hand in the readings
Copy `source/black_hole_client.h` into your mod. It is one C header without dependencies, MIT licence.

```c
#include "black_hole_client.h"
static bh_client bh = BH_CLIENT("your_mod_id");        /* up to 11 characters: a-z 0-9 _ */

/* about every 50 ms, from a thread that is not decoding */
float db[4] = { middle0, middle1, left, right };       /* receivers 0 to 3, in dB with your own zero; NAN = no reading */
bh_send_strength(&bh, BH_LEFT_FOLD_RIGHT_FOLD, gain_db, db);
```

- **Selection:** what the two side switches really were at that moment. Choices: `BH_LEFT_FOLD_RIGHT_FOLD`, `BH_LEFT_BAND_RIGHT_FOLD`, `BH_LEFT_FOLD_RIGHT_BAND`, `BH_LEFT_BAND_RIGHT_BAND`. "Band" is the headband antenna. If you don't know, use `BH_SELECTION_UNKNOWN`; the file then says only left and right.
- **Gain:** one number for all four receivers, or `BH_NO_GAIN`. If your receivers have different gains, take the gain out of the strengths first, or they can't be compared.
- The call never waits for the recorder or the card. Without a recorder it returns -1 and does nothing.

## 2. Hand in short raw looks (only if you want them)
```c
if (bh_wants_looks()) {                                /* the setting is on and the card has room */
    int64_t t = bh_now_ms();                           /* time of the first sample */
    uint8_t *p = bh_look_begin(&bh, bytes);            /* memory for one look, or NULL */
    /* fill it with .iqp frames, see below */
    bh_look_send(&bh, selection, gain_db, centre_hz, 15360000, t);
}
```

- Tested size: 30 ms, twice a second. That is 3.7 MB a look and about 440 MB a minute. The largest look taken is 16 MB.
- The recorder holds at most 24 MB of looks while the card is busy. That comes on top of what your mod uses.
- The selection must be known, otherwise the look is refused.
- **Frames:** a 16-byte header, little-endian: `u32 0x31505149, u16 counter, u8 4, u8 0, u16 n, u16 peak, u32 samples lost before this frame`. Then n times 8 signed bytes: `I0 Q0 I1 Q1 I2 Q2 I3 Q3`. This is OpenOFDM's format 4.

## 3. Record
1. Install the recorder and turn on **Black Hole Recorder > Record > With everything**.
2. For looks, also turn on **Raw signal looks** and put in an SD card.
3. Start your mod and fly or walk. It stops when you set Record to Off or switch the goggles off. A pulled battery can cost the last 10 seconds.

## 4. Where it is
| What | Where |
|---|---|
| Newest values, once a second | `/tmp/black-hole/latest.csv` |
| Every value | `/data/tinkerglass/data/black_hole/rec_NNNNNN.csv`, up to 20 files of about 8 MB |
| Looks | SD card, `BlackHole/<session>/look_NNNNNN.iqp` with a `.json` each |

A look and a recording belong together when their session number is the same. The `t_ms` in the `.json` is on the recording's clock.

## 5. Read it
`Black Hole Analyzer.html` version 0.4 opens the recordings as charts and the looks as spectra, offline in Chrome or Edge. Version 0.3 can't open the looks and draws a line through the time an antenna was switched off. Or read the .csv yourself: `t_ms,kind,name,value,unit,status,source,age_ms`.

- **When a value was measured:** `t_ms` minus `age_ms`, in milliseconds since power-on. All four values of one call share it.
- **Names:** `rx_middle_0`, `rx_middle_1`, `rx_left_fold`, `rx_left_band`, `rx_right_fold`, `rx_right_band`. With an unknown selection: `rx_left`, `rx_right`.
- **Switching:** an `rx_selection` event at each change, and again at the start of each new file. `rx_gain_db` works the same way.
- **Missing data:** `gap` events with a count: `strength_lost_N`, `looks_lost_N`, `lines_lost_N`. An antenna that is not switched on has no rows. Don't draw a line across the hole.
- **Side by side:** four antennas at one moment. The headband and the fold-out of one side share a receiver, so those two are never measured at the same moment.

## What is not known
- How it behaves on real goggles: picture, heat, free memory, how long a real card pauses.
- Whether the radio can deliver four raw signals at once while a picture is decoded.
- The strengths are not calibrated.

Licence: the recorder is AGPL-3.0-or-later, `black_hole_client.h` is MIT.

## In this package
`tinkerglass-mod.zip` is the built mod for the Goggles 3 (firmware 01.00.1600). `source/` is its source, `test/radio_sim.c` a stand-in for a radio mod that shows both calls in use. `samples/` is a recording and two looks from the emulator; all antenna data in it is made up.
