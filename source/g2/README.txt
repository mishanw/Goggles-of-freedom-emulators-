GOGGLES 2 EMULATOR FOR WINDOWS, UPDATE @U@

A pretend pair of DJI Goggles 2 in a window. Try Tinkerglass mods here before they go on real goggles.
Nothing here touches real goggles. There is none of DJI's software in it. Unofficial, free and open source.


START
1. Unzip the whole folder. It needs 4 GB of free space.
2. Double-click START.bat. If Windows warns about it: More info, Run anyway.
   The first time it gets what it needs: QEMU (Windows asks for permission once), Python (only into this
   folder) and 530 MB from Google and Ubuntu. After that it starts in under a minute.
3. A window with the pretend goggles opens, after some seconds with a menu, also without any mods.


BUTTONS
   Drag on the grey pad beside the picture, or its arrows, or arrow keys = swipe on the touchpad
   Click the middle of the pad, or Enter                                 = tap = OK
   Right-click                                                           = tap with two fingers = back
   BACK, or Esc                                                          = the BACK button
   Power, held for 2 seconds                                             = off
You can also click the menu itself. On Tinkerglass's pages the whole picture is the touchpad.
Home screen: right = menu, up = camera settings, down = shortcuts, BACK = Tinkerglass.
Ctrl+Alt+G gives the mouse back if the window holds it.


MODS
Put zips into the folder "mods", without unpacking them, and start again:
1. Tinkerglass built for Goggles 2. On 30 December 2026 there is no finished release of it. It is an open
   proposal by LAP87, for goggles firmware 01.12.0000:
   https://github.com/tinkerglass-org/tinkerglass/pull/266
   Whoever can build it runs:  pnpm tg dev build --platform=zv900
   The normal tinkerglass-0.4.0.zip is for Goggles 3 and is refused here.
2. Mods made for Goggles 2. Others are refused with a message.
The mods are there about a minute after "Ready": the top line changes to "Tinkerglass is running".
Wait for that before you press BACK: BACK during start-up skips the mods, as on real goggles.
Tried so far: that proposal with its Background and Sounds mods.
Start over with new goggles: delete the folder "my-goggles".


SETTINGS
Open settings.txt with Notepad. It is read at every start.
  firmware = 01.12   for the Tinkerglass proposal above;  01.14  for Naco's mod. Only the numbers differ here.
  adb = yes          the adb program of this computer reaches the goggles as emulator-5554. No password, but
                     only this computer can connect. Name the target:  adb -s emulator-5554 shell
  slow = yes         time in the goggles runs only as fast as this computer keeps up with. For video programs.


YOUR OWN PROGRAMS AND RECORDINGS
Put files into the folder "files". At the next start they are in /tmp/inbox inside the goggles.
Type commands in the black window. Example: Naco's receiver and viewer (g2_live, naco_view_g2, a recording
rec.bin and its logo in "files"), three lines:
  D=/data/local/tmp/naco; mkdir -p $D; cp /tmp/inbox/* $D; chmod 755 $D/*
  setprop dji.glasses_service 0; cd /data/local/tmp/naco; (./naco_view_g2 >view.out 2>&1 &)
  cd /data/local/tmp/naco; (./g2_live --step --threads 3 --canvas mem --file /tmp/inbox/rec.bin >live.out 2>&1 &)
--step: as fast as it can be decoded, here several times slower than real time. With slow = yes leave --step
out: the picture then runs correctly in the goggles' own, slower time. Set firmware = 01.14 for Naco's programs.
Take Tinkerglass's zip out of "mods" for this: while it runs, the menu stays on top of the picture.
setprop dji.glasses_service 1  brings the menu back.


WHAT IS CONFIRMED, WHAT IS NOT
There were no Goggles 2 here to compare with. "Confirmed" = somebody else measured it on real ones.
- Confirmed (by the proposal above): Android version, model names, touchpad and BACK button, where mods are
  installed, how they start at power-on, screen layers.
- Confirmed (by Naco): the screen's timing, 100.08 Hz.
- From DJI's manual: names in the menu and the gestures. The look of the menu is our own.
- Carried over from our Goggles 3 emulator, not checked for Goggles 2: details of the start-up and of the
  screen library.
- Different: 2 GB of memory (real ones have 512 MB), a newer kernel, much slower.
- Missing: radio, Wi-Fi chip, video decoder chip, head tracking, USB devices, sound. So no live video, and mods with
  their own radio program (analog, HDZero, HaloOS, OpenDJI, Naco and others) can't receive anything here.
  Of those only Naco was tried: its receiver and viewer show a picture from a made-up recording.
A mod that works here is NOT proven safe on real goggles.
A mod that fails here is a good reason not to install it.


IN THE BLACK WINDOW you can type
  shot picture.png   saves the screen (into this folder)
  key BACK           BACK button; also OK (tap) and UP DOWN LEFT RIGHT (swipes)
  tap, tap2          a tap, a tap with two fingers
  swipe left         a swipe; also right, up, down
  hold 3             a finger rests on the touchpad for 3 seconds; hold BACK 3 holds that button
  push file /data/x  copies a file into the running goggles;  pull /data/x file  gets one out
  cut                pulls the battery and switches on again
  off                switches off
  anything else      is run inside the goggles as a command


WHOSE IS WHAT
Our own files: MIT licence, except emulator\g3install.py: AGPL-3.0-or-later (it follows Tinkerglass's installer).
The sources of the programs inside the disks are in the folder "source".
Downloaded from their makers, not in this zip: QEMU (GPL-2.0), Python, Android 9 system image from Google
(https://developer.android.com/studio/terms), Ubuntu's kernel (GPL-2.0,
https://launchpad.net/ubuntu/+source/linux/6.8.0-166.166).
Facts about Goggles 2: LAP87's proposal, the notes of Naco (nacofpv), DJI's manual.
Tinkerglass and the mods belong to their authors.
