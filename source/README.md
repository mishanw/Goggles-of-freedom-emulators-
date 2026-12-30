# Goggles 3 emulator

A pretend pair of DJI Goggles 3 on a computer. Install a Tinkerglass mod in it, start it, pull the battery, see what happens. Nothing here touches real goggles, and there is **none of DJI's software** in it.

Unofficial. Not made, checked or supported by DJI or by the authors of any mod.

![The emulator running real mods](emulator-overview.png)

## Start it

You need Linux (tried on Ubuntu 24.04), about 4 GB of free space and one download of 530 MB.

    sudo apt install qemu-system-arm qemu-system-gui e2fsprogs binutils unzip curl python3
    sh start.sh

The first time it gets Google's and Ubuntu's files, checks them and makes the disks. Then a window opens with a menu, also without any mods. `sh start.sh --big` makes the window larger; you can also drag it.

**The menu is our own, not DJI's system.** It has the same five buttons (Status, Album, Transmission, Settings, More) and the same button behaviour, so that you find your way. Brightness really changes the picture; the other settings are only remembered, because there is no drone and no radio.

| Goggles | Mouse | Keys |
|---|---|---|
| Multifunction button | the round pad beside the picture | arrow keys, Enter = OK |
| BACK | BACK below it | Esc |
| Power | hold Power for 2 seconds: off | type `off` in the terminal |

You can click the menu itself too, and Tinkerglass's pages: the mouse acts as the pointer of a motion controller. From the home screen: OK or right = menu, up = camera settings, down = shortcuts, left = Tinkerglass.

The folder `my-goggles` is one pretend pair of goggles. It keeps what you install; delete it for new ones. In the terminal you can type shell commands that run inside, or `key BACK`, `shot picture.png`, `cut` (pulls the battery), `off`.
By hand: `python3 g3emu.py OTHER-FOLDER`, with `--inbox FOLDER` for files that appear in `/tmp/inbox`.

## Install mods in it

Put these zips into the folder `mods`, packed as they are: Tinkerglass itself (`tinkerglass-0.4.0.zip` from [its releases](https://github.com/tinkerglass-org/tinkerglass/releases)) and the mods' release zips. Then `sh start.sh` again (`--only analog,pcdisplay` picks from them).

With only Tinkerglass's zip you get the mods it switches on by itself, and Analog. Some mods need a newer Tinkerglass than 0.4.0 (Kookaburra 0.44, for example); it says so, and you then need a bundle built from Tinkerglass's newest source (`pnpm tg dev build`).

New zips are installed at the next start. The mods are there about a minute after "Ready"; then open More.

For the tests below: `python3 g3install.py FILES/full ZIP...` makes the install files, then `python3 tests/start.py good FILES` installs them, restarts twice and holds BACK at power-on.

Open a mod's menu entry as a tap would (inside): `echo analog.0 > /data/tinkerglass/run/menu/.l; mv /data/tinkerglass/run/menu/.l /data/tinkerglass/run/menu/launch-test-1-1`

## What a pass means

**It means:** the mod's real program starts, draws, stops and leaves the start-up files alone; Tinkerglass goes back to the normal menu when a mod crashes or hangs; a dead battery in the middle of an install does not stop the next start.

**It does NOT mean that a mod is safe on real goggles.** This is built from what the mods' authors wrote down about the goggles. It can't show:
- anything the radio chip does: live radio, heat, transmit power. There is **no radio**
- mistakes in DJI's own programs, or how a mod's hooks fit into them. The menu here is a stand-in
- the real flash memory, boot loader, and DJI's checks before Android starts
- speed: the pretend processor is several times slower, so timing and delay mean nothing here

A **fail** is worth more than a pass: it is a reason not to install.

## What is real

| Part | Real or stand-in |
|---|---|
| Processor and system | 64-bit ARM machine (Cortex-A55) in QEMU, Ubuntu's ARM kernel, Google's Android 9 base libraries |
| Tinkerglass and the mods | the real files |
| Start order, read-only /vendor, saved start command | imitated from Tinkerglass's documents (`src/g3init.c`) |
| Files the start depends on | checked at every power-on; a changed one stops it with "BRICK" |
| Screen layers, buttons | stand-in for DJI's library; wrong calls are reported as "HAL MISUSE" |
| Menu | our own (`src/glasses.c`); item names follow DJI's manual |
| Battery, fan, temperature log | made-up readings (`tools/made_up_telemetry.py`) |
| Radio, Wi-Fi chip, video decoder chip, 2D graphics chip, USB | missing |

## Which mods get how far

Without a radio, a mod can be installed, updated, removed, restarted, opened and closed, and its menus, scripts, logs and error messages can be tried. Tried so far:

- **Analog, Tinkerglass's settings, Black Hole Recorder:** run. Analog also shows a picture from a recording.
- **Kookaburra 0.44.0:** installs, survives a restart, and its entry opens. It ends where it needs the Wi-Fi chip. Started by hand with `KOOKA_BRIDGE_ARGS=-N`, its main-radio session gets as far as opening the display and starting the decoder, not to a radio. No live picture: there is no radio or video decoder chip, and its decoder is far too slow here.
- **PC Display:** needs the video decoder chip, so it does not answer unless started with `-N` (no picture).

## Tests

`FOLDER` holds `full/` (install files from `g3install.py`), for some tests also `other/` (a second version) or `crash/` (one with Tinkerglass's own crash test mod).

    tests/start.py good|init|fail|hang|later FOLDER      real restarts with a good mod or a broken one
    tests/powercut.py install|update|remove|start FOLDER SECONDS...    battery pulled that many seconds after the beginning
    tests/snaps.py install|update|remove FOLDER          battery pulled at every moment of it, each result started again (long)
    tests/menus.py FOLDER PICTURES                       opens mods' menus and takes pictures
    tests/recorder.py, recorder_pick.py, replay.py       for the Black Hole Recorder mod
    tests/sdcard.py                                      a pretend SD card with a set speed; see the top of the file

`tools/mkrec.py` makes a test signal in Analog's recording format, `tools/iqconv.py` turns a recording from Open58 into it, and `tools/replay.py` plays a goggles video and its log back together. Replay folders and logs can hold serial numbers and pictures of your home: don't share them.
`Emu(slow=True)` slows the clock inside down, so that Analog's picture from a recording is right, in slow motion.

## Licences

- Everything here is MIT (`LICENSE-MIT.txt`), except `src/sdcap.c` (builds on [OpenOFDM](https://github.com/OpenOFDM/openofdm)) and `g3install.py` (follows Tinkerglass's installer), both AGPL-3.0-or-later. `bin/` is `src/` compiled with the Android NDK (`build.sh`). `src/font.h` is drawn from DejaVu Sans (`FONT-LICENSE.txt`).
- Not in this package, `setup.sh` gets them from their makers: the Android 9 system image from Google, under [its terms](https://developer.android.com/studio/terms), and Ubuntu's kernel 6.8 (GPL-2.0, [source](https://launchpad.net/ubuntu/+source/linux/6.8.0-166.166)).
- [Tinkerglass](https://github.com/tinkerglass-org/tinkerglass) and the mods in the picture belong to their authors and are not included.
