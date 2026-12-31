ASCENT GOGGLES EMULATOR, Update @U@
Pretend Caddx Ascent goggles with fpvOS in a window on your computer. No goggles needed, and nothing is sent to real ones.

WHAT IT IS
fpvOS is a free, open replacement for the software on Caddx Ascent receivers and goggles. Its real goggles program (kestrel-gnd) runs inside a small pretend computer. Only the screen, the video chip and the key chip are pretend. This is NOT the software that Ascent goggles are sold with: that one is closed and is not in here. fpvOS itself calls its Ascent goggles version experimental.

START
@START@
The first time it downloads Linux (about 100 MB, from Ubuntu). Later starts take about 10 to 20 seconds.
  Arrow keys   move            Enter   OK (opens the menu)
  Esc          back (without a menu: the gallery)
  Space        record button   L       pair button
The buttons beside the picture do the same. In the black window, type  help  for more commands, and  off  to switch off.
After a few seconds a test picture comes, with the flight display on top. The flight data are made up, by the fpvOS makers.

YOUR OWN PICTURE
settings.txt says how to show Open58, a capture device, a window or a video instead of the test picture.

YOUR OWN VERSION OF THE GOGGLES PROGRAM
Build kestrel-gnd with our small addition (folder source: -DKESTREL_EMULATOR=ON, see HOW-TO-BUILD.txt), and put the file kestrel-gnd into the folder sd-card. It then runs instead of the built-in one.
Files that the goggles write to the card come back into the folder when you type  off  (not when you just close the window).

WHAT IT CAN'T DO
- No radio: the pictures don't come from a real or decoded signal, and pairing finds nothing.
- No recording and no playback.
- No heat and no firmware update.
- It is slow: expect 5 to 15 pictures a second.
- Something that works here can still go wrong on real goggles. If it fails here, don't put it on real ones.
- Tested on Linux. The Windows version has not been tried on a real Windows PC yet.

THANKS
The fpvOS makers: https://github.com/gehee/fpvOS
This is a hobby project, not made or checked by Caddx or fpvOS. Licences: see the folder licenses.
