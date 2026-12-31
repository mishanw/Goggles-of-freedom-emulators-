# Sample video

`christmas-tree.mp4`: 4 seconds from a small analog drone (Air75), 960 x 720, forwards and then backwards so that it loops. Recorded off the air with a USB adapter, then decoded to a normal video. The noisy lines are from the real signal.

To see it in an emulator (needs [ffmpeg](https://ffmpeg.org) on your computer), type in its black window:

    live file C:\path\to\christmas-tree.mp4

or put `live = file C:\path\to\christmas-tree.mp4` into `settings.txt`. In the HDZero emulator, scan again afterwards if there is no picture.

Your computer decodes the video, so this shows that the emulator's picture works. It does not test a mod's decoder.
