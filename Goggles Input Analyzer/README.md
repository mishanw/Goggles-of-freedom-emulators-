# Goggles Input Analyzer 0.1

One offline page that shows how many dB each antenna input of DJI goggles gained or lost after an antenna change. Open `Goggles Input Analyzer.html` in a browser and choose G3, N3 or G2. Files stay on your device.

| Goggles | Where the numbers come from | Result |
|---|---|---|
| G3 | Analog mod's radio.log (firmware 01.00.1600), Black Hole Recorder 0.2 files, DJI's S2Whole log | each of four receivers; left and right by the antenna in use |
| N3 | Analog mod's radio.log (firmware 01.00.0900), DJI's S2Whole log | each of four antennas |
| G2 | picture bitrate typed in by hand | the goggles as a whole only |

The antennas that were not changed are the measuring stick, so distance and transmitter power mostly cancel out. Change one antenna at a time.

## Checked
- 800 made-up swaps with noise and turns: the true value was inside the shown range at least 95 % of the time, the direction never wrong. The noise is invented, so this checks the arithmetic, not real antennas.
- The Analog mod's log format, and DJI logs without a drone connected.

## Not checked
- **No real antenna swap yet**, no real radio.log, no DJI log with a drone connected, no N3 or G2 in hand.
- Which G3 connector goes where inside: the projects disagree about ANT2 to ANT5.

`src/`: core.js (reading, comparing), page.html, build.py (makes the page), test.js (`node src/test.js`). Licence: MIT ([LICENSE-MIT.txt](LICENSE-MIT.txt)). Built on what the Analog mod, fpvOS and OpenDJI found out.
