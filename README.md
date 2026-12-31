# Goggles of Freedom: emulators and tools

**Emulators:** a pretend pair of goggles on your computer: DJI Goggles 3, Goggles 2 and N3, and now also [HDZero and Ascent goggles](#hdzero-and-ascent-goggles-new). Try a mod in it before it goes on real goggles: install it, start it, pull the battery, see what happens.

**Tools:** [Black Hole Tools](Black%20Hole%20Tools/) and the [Goggles Input Analyzer](Goggles%20Input%20Analyzer/) for recordings, logs and antennas, [further down](#tools).

Unofficial. Not made, checked or supported by DJI, HDZero, Caddx, fpvOS or by the authors of any mod. There is no DJI software in here.

![The Goggles 3 emulator](source/emulator-overview.png)

## Emulators

The newest version for each pair of DJI goggles, each in its own folder:

| | Windows | Linux | Version | How to |
|---|---|---|---|---|
| [Goggles 3](Goggles%203/) | [Windows](Goggles%203/Goggles%203%20Emulator%20-%20Windows%20-%20Update%205.zip) | [Linux](Goggles%203/Goggles%203%20Emulator%20-%20Linux%20-%20Update%205.zip) | Update 5, live video, HDZero, Avatar and Ascent signals | [readme](source/README.md) |
| [Goggles 2](Goggles%202/) | [Windows](Goggles%202/Goggles%202%20Emulator%20-%20Windows%20-%20Update%204.zip) | [Linux](Goggles%202/Goggles%202%20Emulator%20-%20Linux%20-%20Update%204.zip) | Update 4 | [readme](source/g2/README.md) |
| [Goggles N3](Goggles%20N3/) | [Windows](Goggles%20N3/Goggles%20N3%20Emulator%20-%20Windows%20-%20Update%203.zip) | [Linux](Goggles%20N3/Goggles%20N3%20Emulator%20-%20Linux%20-%20Update%203.zip) | Update 3, live video | [readme](source/n3/README.md) |

On the page that opens, press the download button. Unpack the zip, then start `START.bat` on Windows or `sh start.sh` on Linux. The first start downloads about 530 MB from Google and Ubuntu, on Windows also QEMU and Python. Put mods' zips into the folder `mods`.

### HDZero and Ascent goggles (new)

Emulators of the goggles themselves, running their own open programs:

| | Windows | Linux | Version | How to |
|---|---|---|---|---|
| [HDZero Goggle, Goggle 2, BoxPro](HDZero%20Goggles/) | [Windows](HDZero%20Goggles/HDZero%20Goggles%20Emulator%20-%20Windows%20-%20Update%202.zip) | [Linux](HDZero%20Goggles/HDZero%20Goggles%20Emulator%20-%20Linux%20-%20Update%202.zip) | Update 2 | [readme](HDZero%20Goggles/README.md) |
| [Ascent Goggles with fpvOS](Ascent%20Goggles/) | [Windows](Ascent%20Goggles/Ascent%20Goggles%20Emulator%20-%20Windows%20-%20Update%201.zip) | [Linux](Ascent%20Goggles/Ascent%20Goggles%20Emulator%20-%20Linux%20-%20Update%201.zip) | Update 1 | [readme](Ascent%20Goggles/README.md) |

![HDZero and Ascent goggles in the emulator](source/brand-goggles/overview.png)

- Menus, buttons and a test picture work. You can run your own build of the goggles' program.
- **Not tested on a real Windows PC yet**, and never compared with real goggles.
- No radio, no recording, no heat. Slow: 5 to 15 pictures a second.
- The Ascent one runs fpvOS, not the software Caddx sells the goggles with.
- The first start downloads about 100 MB from Ubuntu, on Windows also QEMU and Python.
- [Notes: how they work, what was tested, what doesn't work, and why there is no Walksnail one yet](source/brand-goggles/NOTES.md)

![A real recording from a small analog drone in both emulators](source/brand-goggles/christmas-tree.png)

The picture is a real analog recording, decoded on a computer and shown with `live file`. [Try it with the sample video](Sample%20video/).

### HDZero, Avatar and Ascent signals (new, Goggles 3)

Raw HDZero, Walksnail Avatar and Caddx Ascent signals can be fed into the pretend goggles, where a mod's own decoder has to make a picture of them. For people who build or improve a decoder: no goggles, radio or drone needed.

![HDZero, Avatar and Ascent test signals decoded in the emulator](source/three-signals.png)

- Type `live ascent`, `live hdzero` or `live avatar` while the emulator runs. Ascent works by itself (needs ffmpeg on your computer). HDZero needs OpenOFDM's zip, Avatar needs Kookaburra's program.
- **Slow motion:** Ascent about 7 times slower than real, Avatar 60 to 100, HDZero about 90.
- **Only made-up signals so far**, no real recording of these three. The radio part of a mod is not tested.
- [Notes: how it works, what was tested, what is missing](source/SIGNAL-NOTES.md). Short real recordings would help most.

### Live video (Goggles 3 and N3)

The goggles can show a live picture that your computer receives: from [Open58](https://github.com/fredericktky/Open58) with its USB adapter (analog or HDZero), from the window of an HDMI capture device, or the whole screen. Start Open58, watch a channel, start the emulator.

- **Untested with a real adapter running live and on real Windows.** Made-up signals gave 18 pictures a second for analog and 11 for HDZero on Linux.
- Your computer decodes the signal, the goggles show the finished picture. So this doesn't test a mod.
- On Goggles 3, `live signal` feeds the raw analog signal to the goggles' own Analog mod instead. It decodes in slow motion, about 8 times slower than real. Tried with a [real recording of a drone](source/real-analog-recording.png).

### What you should know

- **A mod that works here is not proven safe on real goggles.** A mod that fails here is a good reason not to install it.
- There is no radio, no Wi-Fi chip and no video decoder chip. Live video comes from your computer, see above. Heat can't be shown.
- Everything is several times slower than on real goggles.
- An early Goggles 3 version opened on a real Windows PC. The Windows zips here have only been tried on Linux with Wine.
- Goggles 2 and N3 were never compared with real ones. Their readmes say what is confirmed and by whom.

The emulators' code is in [source](source/); [WORKING-ON-IT.md](source/WORKING-ON-IT.md) says how to change it and make new zips.

## Tools

| Tool | What it does | State |
|---|---|---|
| [Black Hole Analyzer](Black%20Hole%20Tools/analyzer/) | One offline page for raw radio recordings, goggles readings and video. [Get the page](Black%20Hole%20Tools/analyzer/Black%20Hole%20Analyzer.html) | Tested only by us, in Chrome on a computer |
| [Black Hole Recorder](Black%20Hole%20Tools/recorder/) | Tinkerglass mod that records battery, fan, temperatures and antenna strengths that other mods hand in | **Emulator only. Never run on real goggles. Don't fly with it** |
| [Goggles Input Analyzer](Goggles%20Input%20Analyzer/) | One offline page that shows how many dB a new antenna gained or lost. [Get the page](Goggles%20Input%20Analyzer/Goggles%20Input%20Analyzer.html) | No real antenna swap tested yet |
| [Live look](Black%20Hole%20Tools/live-look/) | Windows script for a live look at signals with a TP-Link adapter and Open58. Receives only | **Never run** |
| [Log format](Black%20Hole%20Tools/log-format/) | The CSV format the tools share, an example and a checker | Tested on a computer |

The two pages: download the `.html` file and open it in Chrome or Edge. Your files stay on your computer.

## Licences and thanks

MIT, except the recorder and some files of the emulator (AGPL-3.0-or-later, GPL-2.0 or GPL-3.0): [LICENSES.md](LICENSES.md).
