# Where the time goes: Avatar video in the Goggles 3 emulator

Written 31 December 2026, for Update 6. For anyone who wants to make it faster. It works first, fast comes now.

**Now:** 1 to 2 pictures a second, about 40 times slower than real, on 4 cores of a 2.6 GHz Intel Xeon server without KVM for ARM. An Avatar transmitter sends about 140 bursts a second; the emulator gets through 3 to 4.

## Kookaburra's decoder, one burst on one core

Its own measurement (`kooka-core speed avatar-tree.iqp -r 1 -j 1 -L 0.05 -O 501`), same signal (64QAM), 24 of 24 blocks right in both. A burst lasts 7.2 ms in real life.

| Step | ARM build in the emulator | PC build on the same computer | Times slower |
|---|---|---|---|
| find the burst | 18 ms | 0.14 ms | 130 |
| change the sample rate | 173 ms | 0.43 ms | 400 |
| FFT | 208 ms | 0.60 ms | 350 |
| equalise | 80 ms | 0.31 ms | 260 |
| turn points into bits | 265 ms | 0.60 ms | 440 |
| error correction (LDPC) | 20 ms | 0.51 ms | 40 |
| **all** | **764 ms** | **2.6 ms** | **290** |

The two builds are not the same code (NEON and AVX), so the last column is a hint and no more. None of this says how fast real goggles are.

## Why

- **Half-precision numbers.** The slow steps use 16-bit floats, eight at a time (`fmul v0.8h`). Real goggles do that in one instruction. QEMU does it in software, one number at a time: `float16_mul`, `float16_muladd` and their helpers are the top entries in a profile of QEMU while the picture runs.
- **Whole numbers are cheap.** Error correction works on 8-bit whole numbers, which QEMU turns into real vector instructions of the PC. It is only 40 times slower.
- **Not the cause:** the video chip stand-in and the screen. They only have one or two pictures a second to do, and hardly show in the profile.
- **Start:** two to three minutes the first time, because the made-up signal is made inside the goggles. It is kept for the next time. The mod's start scripts start many small programs, which is slow here as well.

## Ideas, not tried

1. **QEMU:** let its half-precision helpers use the PC's own instructions (F16C with AVX, or AVX512-FP16), or turn `.8h` float operations into vector code. Helps every mod, needs no change in any.
2. **In the decoder:** a 16-bit whole-number path for "bits", FFT and sample rate. Plain 32-bit floats alone did not help in a quick try.
3. **An ARM computer** (Raspberry Pi 5, ARM Mac or server) with QEMU's hardware help: then nothing is translated. It must be a processor that has half-precision itself.
4. **Decode on the PC side** with the mod's own PC build, and only show the picture in the goggles. Real time is likely, but then the ARM code of the mod is not tested.
5. Send fewer bursts for each picture: a picture takes 2.3 bursts now.
6. The signal ready-made in the zip: about 19 MB more, no waiting at the first start.

Try your own build: put `kooka-core-goggles` into the folder `files` and type `live avatar`. The terminal says how many times slower than real it runs.
