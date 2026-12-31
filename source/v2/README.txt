FPV GOGGLES V2 EMULATOR FOR WINDOWS, UPDATE @U@

A pretend pair of DJI FPV Goggles V2 in a window. Try a mod here before it goes on real goggles.
Nothing here touches real goggles. There is none of DJI's software in it. Unofficial, free and open source.
NOT TRIED ON A REAL WINDOWS PC YET. Please say if something goes wrong.


START
1. Unzip the whole folder. It needs 4 GB of free space.
2. Double-click START.bat. If Windows warns about it: More info, Run anyway.
   The first time it gets what it needs: QEMU (Windows asks for permission once), Python (only into this
   folder) and 350 MB from Google and Ubuntu.
3. A window with the pretend goggles opens, with a menu, also without any mods.


TRY TINKER V2 (analog video, by NeonLightzz)
1. Get the zip from  https://github.com/neonlightzz/tinkerv2  (green button "Code", then "Download ZIP").
2. Put it into the folder "mods", packed as it is, and start again. Its own install script runs, unchanged.
3. When the black window says TV2_OK: OK opens the menu, UP goes to its last entry "Analog FPV", OK starts it.
4. OK on SCAN CHANNELS searches. Two pretend transmitters are on: PAL on 5732 MHz (R3) and NTSC on 5880 MHz
   (R7, F8). BACK twice leaves.
It is slow motion: about 5 times slower than real on our computer. Be patient, above all with the scan.


BUTTONS
   Arrow keys or the arrows beside the picture = the joystick
   Enter, or the middle of the pad             = OK
   Esc, or BACK                                = the BACK button
   Power, held for 2 seconds                   = off
Ctrl+Alt+G gives the mouse back if the window holds it.
Start over with new goggles: delete the folder "my-goggles".


SETTINGS
Open settings.txt with Notepad. It is read at every start.
  slow = no      reacts faster, for menus and installing. No steady picture then.
  adb = yes      the adb program of this computer reaches the goggles as emulator-5554
  mode, radio, firmware    pretend to be goggles a mod should refuse


YOUR OWN SIGNAL
A file radio-5800.cs16 in the folder "files" is sent on 5800 MHz, again and again (any other number works too).
Format: raw analog video signal, pairs of 16-bit numbers (I, Q), 15.36 million pairs a second, up to 2 seconds.
Other files there are in /tmp/inbox inside the goggles.


WHAT IT CAN'T TELL YOU
We had no FPV Goggles V2 to compare with. What we know comes from Tinker V2, WTFOS and dji-moonlight-shim.
- The radio, the DJI menu and the screen library are our stand-ins.
- Tinker V2's own kernel module is NOT run here: it fits only DJI's kernel. Ours takes its place, so a fault
  in that module would not show. On real goggles that is the riskiest part.
- No heat, no reception or range, no DJI video, no sound. Memory and speed are different.
A mod that works here is NOT proven safe on real goggles.
A mod that fails here is a good reason not to install it.


IN THE BLACK WINDOW you can type
  shot picture.png   saves the screen (into this folder)
  key BACK           BACK button; also OK UP DOWN LEFT RIGHT
  push file /tmp/x   copies a file into the running goggles;  pull /tmp/x file  gets one out
  cut                pulls the battery and switches on again
  off                switches off
  anything else      is run inside the goggles as a command


WHOSE IS WHAT
Our own files: MIT licence (LICENSE-MIT.txt), the kernel module sdrring.c GPL-2.0.
Inside the disks, with their licences in source\v2\wtfos: WTFOS's mod loader (MIT, fpv.wtf), dinit (Apache-2.0,
Davin McCall), inih (BSD, Ben Hoyt), BusyBox 1.36.1 (GPL-2.0, Ubuntu's build).
Downloaded from their makers, not in this zip: QEMU (GPL-2.0), Python, Android 6 system image from Google
(https://developer.android.com/studio/terms), Ubuntu's kernel (GPL-2.0).
Tinker V2 (GPL-3.0) belongs to NeonLightzz and is not in this zip.
