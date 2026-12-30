# Black Hole Tools

Small tools for FPV radio and goggles work. Made for modding DJI Goggles 3, but the analyzer page works with any recording.

| Tool | What it does | State |
|---|---|---|
| [analyzer](analyzer/) | One offline page for raw radio recordings (frequency, width, PRF, PRI, pulse width, likely modulation, waterfall, antennas side by side), goggles readings and video | Version 0.4. Tested only by us, in Chrome on a computer |
| [recorder](recorder/) | Tinkerglass mod that records battery, fan, temperatures and, from mods that hand them in, antenna strengths and short raw looks | Version 0.2.0. **Emulator only. Never run on real goggles** |
| [live-look](live-look/) | Windows script for a live look at signals with a TP-Link adapter and Open58. Receives only | **Never run** |
| [log-format](log-format/) | The CSV format, an example and a checker | Tested on a computer |

## Try the analyzer (no goggles needed)

1. Download [Black Hole Analyzer.html](analyzer/Black%20Hole%20Analyzer.html), open it in Chrome or Edge and click **Try demo**. It works offline and sends nothing anywhere.
2. For a real Avatar signal, get `moonlight-5735-dual-rx.npy` and `.json` from `tools/moonlight/sample` in [MH1412's repository](https://github.com/mh1412/Artosyn-Reverse-Engineering) and drop both on the page together.
3. Drop `rec_000001.csv` from [recorder/samples](recorder/samples/) on the page: antenna strengths over time. For the raw looks, drop `look_000001.iqp` with its `.json`. Both are made up.

## Before you put the recorder on goggles

- It has only run in an emulator. **Its effect on video timing, heat and free memory is unknown. Don't fly with it.**
- **New Tinkerglass installs are permanent.** Tinkerglass's own guide says `--no-boot-start` keeps mods from starting at power-on, so a restart brings back the stock menu. The files stay installed.
- It is off until you turn it on in its settings. Raw looks are off too; they write about 440 MB a minute to the SD card.
- It can't read the antennas by itself. A mod has to hand the readings in, and none does yet: [how to](recorder/FOR-MOD-AUTHORS.md).

## Licences

MIT ([LICENSE-MIT.txt](LICENSE-MIT.txt)): `analyzer/`, `live-look/`, `log-format/` and `recorder/source/black_hole_client.h`. The rest of `recorder/` is [AGPL-3.0-or-later](recorder/LICENSE.AGPL-3.0), because it is built with Tinkerglass's SDK; see also its [notice](recorder/TINKERGLASS-NOTICE.txt).

Credits: Tinkerglass, OpenOFDM (.iqp format; how to read the goggles' log), Open58, MH1412 and RUB-SysSec for public recordings used for checking (not included). Not affiliated with DJI.
