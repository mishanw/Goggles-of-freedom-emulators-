# Goggles 2 emulator, Update @U@

A pretend pair of DJI Goggles 2 on a computer. Try a Tinkerglass mod in it before it goes on real goggles. Nothing here touches real goggles, and there is **none of DJI's software** in it.

For optional host decoding, see [native Avatar and Ascent setup](native/README.md). Both G2 and G3 support `live iq avatar 5701` and `live iq ascent 5702` after building the native receivers.

Unofficial. Not made, checked or supported by DJI or by the authors of any mod.

![Tinkerglass's Goggles 2 version running in the emulator](emulator-overview.png)

## Start it

You need Linux (tried on Ubuntu 24.04), about 4 GB of free space and one download of 530 MB.

    sudo apt install qemu-system-arm qemu-system-gui e2fsprogs binutils unzip curl python3
    sh start.sh

The first time it gets Google's and Ubuntu's files, checks them and makes the disks. Then a window opens with a menu, also without any mods. `sh start.sh --big` makes the window larger.

| Goggles 2 | Mouse | Keys |
|---|---|---|
| Swipe on the touchpad | drag on the grey pad beside the picture, or click its arrows | arrow keys |
| Tap = OK | click the middle of the pad | Enter |
| Tap with two fingers = back | right-click | |
| BACK button | BACK | Esc |
| Power | hold Power for 2 seconds: off | type `off` in the terminal |

Home screen: right = menu, up = camera settings, down = shortcuts, BACK = Tinkerglass. The emulator's own menu can be clicked too. On Tinkerglass's pages the whole picture acts as the touchpad: drag = swipe, click = OK.

`my-goggles` is one pretend pair of goggles and keeps what you install; delete it for new ones. In the terminal you can type shell commands that run inside, or:

| Command | What it does |
|---|---|
| `tap`, `tap2`, `swipe left` | a tap, a tap with two fingers, a swipe (also right, up, down) |
| `hold 3` | a finger rests on the touchpad for 3 seconds; `hold BACK 3` holds that button |
| `push FILE /data/x`, `pull /data/x FILE` | copies a file in or out while the goggles run |
| `shot picture.png` | saves the picture |
| `cut` | pulls the battery and puts it back |
| `off` | switches off |

## Settings

The file `settings.txt` holds three choices, read at every start:

- `firmware`: 01.12 (build 10.00.81.84, for pull request 266) or 01.14 (build 10.00.81.97, for Naco's mod). Only the version numbers differ in here.
- `adb = yes`: the adb program of this computer reaches the pretend goggles, as `emulator-5554` (the start says which). `shell`, `push`, `pull`, `exec-out` and `forward` to tcp ports are there; `reboot` and `remount` are not. Only this computer can connect, and there is no password. Name the target, for example `adb -s emulator-5554 shell`, so that a script never picks real goggles on the USB cable. `getprop ro.serialno` says `EMULATOR-G2`.
- `slow = yes`: a second in the goggles lasts as long as this computer needs for it. Heavy video programs then keep up, and everything takes longer.

The same as options: `sh start.sh --firmware 01.14 --adb --slow`.

## Mods

Put zips into the folder `mods`, packed as they are, and run `sh start.sh` again:

1. **Tinkerglass built for Goggles 2.** On 30 December 2026 there is no finished release of it. It is an open proposal: [pull request 266](https://github.com/tinkerglass-org/tinkerglass/pull/266) by LAP87, for goggles firmware 01.12.0000. Whoever can build it runs `pnpm tg dev build --platform=zv900`, which makes the zip in `out/`. The normal `tinkerglass-0.4.0.zip` is for Goggles 3 and is refused here.
2. **Mods made for Goggles 2** (their zip lists `zv900`). Others are refused with a message.

The mods are there about a minute after "Ready": the top line changes to "Tinkerglass is running". Wait for that before you press BACK: **BACK during start-up skips the mods**, as on real goggles.

Tried so far: pull request 266 as of 30 December 2026 with its Background and Sounds mods. It installs, starts healthy again after power-on, and its pages work with swipes and taps.

**Mods that bring their own radio program** (analog, HDZero, Walksnail receivers, HaloOS, OpenDJI and others) need the radio chip. There is none here, and none of them has been tried.

## Your own programs and recordings

Put files into the folder `files`. At the next start they are in `/tmp/inbox` inside the goggles (read-only; copy a program to `/data/local/tmp` and `chmod 755` it). Or use `push` or adb while they run.

**Naco**, the analog mod for Goggles 2, runs in parts. Its receiver (`g2_live --file`) decoded a made-up test signal and its viewer (`naco_view_g2`) showed it; its menu opens. Version 0.5.31, both built from its code without changes. Its start script was not tried: it loads a changed program into the radio chip over USB, and there is no such chip here. It is made for firmware 01.14: set that in `settings.txt`. With both programs, a recording and the logo in `files`:

    D=/data/local/tmp/naco; mkdir -p $D; cp /tmp/inbox/* $D; chmod 755 $D/*
    setprop dji.glasses_service 0; cd /data/local/tmp/naco; (./naco_view_g2 >view.out 2>&1 &)
    cd /data/local/tmp/naco; (./g2_live --step --threads 3 --canvas mem --file /tmp/inbox/rec.bin >live.out 2>&1 &)

`--step` takes the recording as fast as it can be decoded, here several times slower than real time. With `slow = yes` leave `--step` out: 6 seconds of signal were then decoded in 6.03 seconds of the goggles' own time, and the picture was timed to the panel as on real ones (59.94 Hz, 3465 x 1144). `setprop dji.glasses_service 1` brings the menu back. Take Tinkerglass's zip out of `mods` for this: while it runs, the menu stays on top of the picture.

## What is confirmed for Goggles 2, and what is not

There were no Goggles 2 here to compare with. "Confirmed" means that somebody else measured it on real ones and wrote it down.

| Part | State |
|---|---|
| Android 9, 64-bit ARM, model names, firmware build 10.00.81.84 (01.12.0000) | confirmed by pull request 266 |
| Touchpad (size, event7), one button (BACK, event0) | confirmed by pull request 266 |
| Install only in /data, start through the saved command about 4 s after power-on, SELinux switch | confirmed by pull request 266 |
| Properties that stop and start DJI's menu and sound programs | confirmed by pull request 266 |
| Menu layer 5, video layer 4, 1920x1080 | confirmed by pull request 266 |
| Place of the colour part in a picture record | two sources disagree (Tinkerglass +0x60, Naco +0x54). The emulator accepts both and reports the first as "HAL MISUSE" |
| Panel timing 100.08 Hz (237600 kHz, 1920 2040 2084 2135, 1080 1096 1098 1112), mode 2011 | read from real ones by Naco |
| Changing the panel timing | one timing for all programs; it starts at the next refresh, and that one lasts 7.5 ms longer (9.5 ms when lines are taken away), as Naco measured. Our guess: that this holds for every change |
| Panel mode 1920 while a program's own timing is in force | read once by Naco on real ones |
| Picture memory (`libduml_fb.so`) | stand-in after Naco's description. A buffer that is pushed again is drawn straight from the program's memory |
| `/dev/ashmem` | stand-in: the kernel here has none, so opening it gives an ordinary memory file |
| Menu names and gestures | from DJI's manual; look and exact order are our own |
| How the saved command is read and deleted; files the start depends on; screen library's other calls | carried over from our Goggles 3 emulator, not checked for Goggles 2 |
| Memory (2 GB here, 512 MB on real ones), kernel (6.8 here, 4.9 on real ones), speed | different. A mod that needs too much memory will not be noticed here |
| Radio, Wi-Fi chip, video decoder chip, head tracking, USB devices, sound | missing |
| Battery, fan and temperature readings | made up |

**A mod that works here is NOT proven safe on real goggles.** A mod that fails here is a good reason not to install it.

## Tests

`python3 g3install.py FILES/full ZIP...` makes the install files, then `python3 tests/start.py good FILES` installs them, starts twice with the battery pulled in between and holds BACK at power-on. The programs are called g3... because they are shared with our Goggles 3 emulator.

## Licences

- `native/` (decoders you build for this computer): `iq.cpp` (with [fpvDROID](https://github.com/Auburn/fpvDROID)) and `stream.cpp` (with [Kookaburra](https://github.com/lyrebird-fpv/kookaburra-fpv)) are GPL-2.0-only, text in `signals/LICENSE-GPL-2.0.txt`. The rest of `native/` is MIT.
- Everything else here is MIT (`LICENSE-MIT.txt`), except `src/sdcap.c` (builds on [OpenOFDM](https://github.com/OpenOFDM/openofdm)) and `g3install.py` (follows Tinkerglass's installer), both AGPL-3.0-or-later. `bin/` is `src/` compiled with the Android NDK (`build.sh`). `src/font.h` is drawn from DejaVu Sans (`FONT-LICENSE.txt`).
- Not in this package, `setup.sh` gets them from their makers: the Android 9 system image from Google, under [its terms](https://developer.android.com/studio/terms), and Ubuntu's kernel 6.8 (GPL-2.0, [source](https://launchpad.net/ubuntu/+source/linux/6.8.0-166.166)).
- Facts about Goggles 2 come from LAP87's pull request 266 to [Tinkerglass](https://github.com/tinkerglass-org/tinkerglass), the notes of Naco (nacofpv) and DJI's manual. Thank you. None of their code is in here.

See [native HDZero and analog IQ](native/CS16.md) for the host decoder, sample sender and latency results.
