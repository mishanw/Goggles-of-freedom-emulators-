# FPV Goggles V2 emulator, Update @U@

A pretend pair of DJI FPV Goggles V2 on a computer. Try a mod in it before it goes on real goggles. Nothing here touches real goggles, and there is **none of DJI's software** in it.

Unofficial. Not made, checked or supported by DJI, fpv.wtf or the author of any mod.

![Tinker V2 running in the emulator, with our test picture](emulator-overview.png)

The first mod in it is **[Tinker V2](https://github.com/neonlightzz/tinkerv2)** by NeonLightzz: analog video with the goggles' own radio. Its zip runs unchanged: its installer, menu entry, scanner and picture. It is not included, get it from its page.

## Start it

You need Linux (tried on Ubuntu 24.04), 4 GB of free space and one download of 350 MB. On Windows use the Windows zip (it ran for an hour on a real Windows PC, menu only, without Tinker V2).

    sudo apt install qemu-system-arm qemu-system-gui e2fsprogs binutils unzip curl python3
    sh start.sh

| Goggles | Keys | Mouse |
|---|---|---|
| Joystick | arrow keys | the arrows beside the picture |
| OK | Enter | the middle of the pad |
| BACK | Esc | BACK |
| Power | `off` in the terminal | hold Power for 2 seconds |

Put Tinker V2's zip into the folder `mods`, packed as it is, and start again. When the terminal says `TV2_OK`: OK opens the menu, UP goes to the last entry, **Analog FPV**, OK starts it. BACK twice leaves. Two pretend transmitters are on: PAL on 5732 MHz (R3) and NTSC on 5880 MHz (R7, F8).

It runs in **slow motion**, about 5 times slower than real on a computer with 4 cores. With `slow = no` in `settings.txt` everything reacts faster, but there is no steady picture.

## For people who make mods

- `mode`, `radio` and `firmware` in `settings.txt` make goggles that a mod should refuse.
- `adb = yes`: the adb program of this computer reaches the goggles as `emulator-5554`. Name the target, so that a script never picks real goggles on the USB cable.
- `cut` in the terminal pulls the battery. Other commands: `help`.
- Your own signal: a file `radio-5800.cs16` in the folder `files` is sent on 5800 MHz, again and again. Pairs of 16-bit numbers (I, Q), 15.36 million pairs a second, up to 2 seconds. Real recordings of other goggles can be converted to this.
- `python3 tests/v2.py ZIP` installs a zip, starts and leaves the mod, kills it, hangs it, pulls the battery, and tries the wrong firmware.

## What was tested with Tinker V2 0.2.0

Its zip, unchanged, on Linux:

- its own installer checks the goggles and installs; "Analog FPV" appears in the menu and starts from there
- the scan goes through 47 channels and turns green on the channels around the two transmitters, on no others
- colour picture on PAL and NTSC. The mod's own counter says 24 to 25 and 28 pictures a second in the goggles' time. Its author names 20 to 23 and 26 to 28 on real ones. That is close, but no proof that the speed here is right
- BACK twice, a crash, a hang and a killed starter: DJI's menu comes back each time
- battery pulled at four moments of the installation and once while watching: starts into the menu
- installing over itself, and uninstalling: nothing of it stays
- other goggles firmware or unknown radio firmware: refused, nothing changed. FPV Drone mode: does not start

The Windows zip ran only in a Windows mode on Linux.

**What we could not test:** real goggles, a real transmitter, Windows, delay, heat.

## What is real here and what is not

We had no FPV Goggles V2 to compare with. Our facts come from the code of Tinker V2, [WTFOS](https://github.com/fpv-wtf/wtfos) and [dji-moonlight-shim](https://github.com/fpv-wtf/dji-moonlight-shim), whose authors worked on real ones.

| Part | State |
|---|---|
| WTFOS mod loader, menu hook, dinit | the real programs, compiled from their public code |
| 32-bit Android shell, tools, base libraries | real, from Google's Android 6 image. The version on real goggles may differ |
| Places in memory of the raw signal, its speed, the tune and stop commands, picture layout, button codes, firmware checks | as Tinker V2 and dji-moonlight-shim use them |
| Radio | stand-in: writes a made-up signal where the mod looks for it. No noise from the real world, no antennas, automatic gain only roughly |
| **Tinker V2's kernel module** (`sdrring.ko`) | **not run.** It is built for DJI's kernel only. Ours takes its place. A fault in the real one would not show here, and a kernel fault is what can freeze real goggles |
| Radio firmware | stand-in: the check of its first 4096 bytes is answered with the known answer |
| DJI's menu and screen library | stand-ins; names of functions are real, look and timing are ours |
| Kernel (6.8 here, 4.9 on real ones), memory, speed | different |
| Heat, reception, range, DJI video, sound, head tracking | missing |

**A mod that works here is NOT proven safe on real goggles.** A mod that fails here is a good reason not to install it. Bricks can't be ruled out by any test here.

## Licences

- Ours: MIT (`LICENSE-MIT.txt`), except `v2/src/sdrring.c` (GPL-2.0) and `g3install.py`, `src/sdcap.c` (AGPL-3.0-or-later, not used by this model).
- In `v2/wtfos`, with their licences: [wtfos-modloader](https://github.com/fpv-wtf/wtfos-modloader) (MIT), [dinit](https://github.com/davmac314/dinit) (Apache-2.0), [inih](https://github.com/benhoyt/inih) (BSD), BusyBox (GPL-2.0, see `BUSYBOX.txt` there).
- Not in this package, `setup.sh` gets them: the Android 6 system image from Google, under [its terms](https://developer.android.com/studio/terms), and Ubuntu's kernel 6.8 (GPL-2.0).
- Tinker V2 is GPL-3.0 and belongs to NeonLightzz. None of its code is in here. Thank you, and thanks to the fpv.wtf team.
