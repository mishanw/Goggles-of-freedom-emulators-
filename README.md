# Goggles of Freedom: emulators

A pretend pair of DJI goggles on your computer. Try a Tinkerglass mod in it before it goes on real goggles: install it, start it, pull the battery, see what happens.

Unofficial. Not made, checked or supported by DJI or by the authors of any mod. There is no DJI software in here.

![The Goggles 3 emulator](source/emulator-overview.png)

## Download

The newest version for each pair of goggles, each in its own folder:

| | Windows | Linux | Version | How to |
|---|---|---|---|---|
| [Goggles 3](Goggles%203/) | [Windows](Goggles%203/Goggles%203%20Emulator%20-%20Windows%20-%20Update%202.zip) | [Linux](Goggles%203/Goggles%203%20Emulator%20-%20Linux%20-%20Update%202.zip) | Update 2 | [readme](source/README.md) |
| [Goggles 2](Goggles%202/) | [Windows](Goggles%202/Goggles%202%20Emulator%20-%20Windows%20-%20Update%204.zip) | [Linux](Goggles%202/Goggles%202%20Emulator%20-%20Linux%20-%20Update%204.zip) | Update 4 | [readme](source/g2/README.md) |
| [Goggles N3](Goggles%20N3/) | [Windows](Goggles%20N3/Goggles%20N3%20Emulator%20-%20Windows%20-%20Update%201.zip) | [Linux](Goggles%20N3/Goggles%20N3%20Emulator%20-%20Linux%20-%20Update%201.zip) | Update 1 | [readme](source/n3/README.md) |

On the page that opens, press the download button. Unpack the zip, then start `START.bat` on Windows or `sh start.sh` on Linux. The first start downloads about 530 MB from Google and Ubuntu, on Windows also QEMU and Python. Put mods' zips into the folder `mods`.

## What you should know

- **A mod that works here is not proven safe on real goggles.** A mod that fails here is a good reason not to install it.
- There is no radio, no Wi-Fi chip and no video decoder chip: no live video. Heat can't be shown either.
- Everything is several times slower than on real goggles.
- An early Goggles 3 version opened on a real Windows PC. The Windows zips here have only been tried on Linux with Wine.
- Goggles 2 and N3 were never compared with real ones. Their readmes say what is confirmed and by whom.

The code is in [source](source/); [WORKING-ON-IT.md](source/WORKING-ON-IT.md) says how to change it and make new zips.

## Licences and thanks

MIT, except two files under AGPL-3.0-or-later: [LICENSES.md](LICENSES.md).
