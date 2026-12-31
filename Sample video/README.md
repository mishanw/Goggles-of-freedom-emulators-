# Sample video

`christmas-tree.mp4`: 4 seconds from a small analog drone (Air75), 960 x 720, forwards and then backwards so that it loops. Recorded off the air with a USB adapter, then decoded to a normal video. The noisy lines are from the real signal.

To see it in an emulator (needs [ffmpeg](https://ffmpeg.org) on your computer), type in its black window:

    live file C:\path\to\christmas-tree.mp4

or put `live = file C:\path\to\christmas-tree.mp4` into `settings.txt`. In the HDZero emulator, scan again afterwards if there is no picture.

Works in Goggles 3 (Update 4 and newer), Goggles 2 (Update 7), Goggles N3 (Update 3), and the HDZero and Ascent goggles. In Goggles 3, Goggles 2 and N3, Esc (BACK) closes the menu in front of the picture.

## Goggles 2, older versions (Update 4)

That version has no `live`, so there is a second file, already unpacked into pictures: `christmas-tree-goggles-2.g3y.gz`. No ffmpeg needed.

1. Put it into the emulator's folder `files`, then start the emulator.
2. In its black window, type these two lines:

        gunzip -c /tmp/inbox/christmas-tree-goggles-2.g3y.gz > /data/local/tmp/tree.g3y
        (while g3play /data/local/tmp/tree.g3y; do :; done >/dev/null 2>&1 &)

3. Press Esc (BACK) to close the menu. The clip plays over and over, small, in the middle, until you switch the goggles off.

## What it shows

Your computer decodes the video, so this shows that the emulator's picture works. It does not test a mod's decoder.
