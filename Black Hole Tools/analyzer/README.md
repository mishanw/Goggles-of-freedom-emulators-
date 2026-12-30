# Black Hole Analyzer 0.4

One offline page for radio recordings, goggles readings and video, alone or together. Open `Black Hole Analyzer.html` in Chrome or Edge and drop files on it. Nothing leaves the computer. **New on 2026-12-30: tested only by its maker, only in Chrome.**

- **Radio recordings** (.iqp 8+8 bit, four antennas and phase, .cs16, .cs8, .cu8, .cf32, complex64 .npy, with their .json): frequency, width, PRF, PRI, pulse width, modulation guess, pulse list, waterfall, and the spectrum at a marker. Without a .json, type the sample rate and middle frequency yourself.
- **Antennas** (new in 0.4): a tab for each antenna in the recording, and all of them side by side with the strongest marked. Reads .npy with several antennas, .iqp with four, and Open58 pairs `NAME.cs16` + `NAME-b.cs16`.
- **Goggles readings** (tgbb-0.2 .csv, see `../log-format/`): charts, statistics, events. Drop the parts of one long recording together.
- **Video** beside the charts. Say when video and radio start, tick "Move together", and moving in one part moves the others.

## Limits
- Antenna strengths compare only if the receivers have the same gain. That is not calibrated. Never tried with real goggles.
- Watching a live folder means a new picture every few seconds, not smooth video.
- No radio recording of the same flight as a video and log was tried yet. Lining up is as good as one video frame; drifting clocks are not corrected.
- Signals at the same moment are told apart only with about 0.6 MHz or more of empty space between them. Those more than about 30 dB weaker than the strongest can be hidden.
- Modulation is a guess. "OFDM" with high confidence is well founded, the others are weak. Strength is relative, not dBm.
- It measures from the outside: no video decoding, no drone IDs.

Radio measuring was checked against a separate calculation on two public recordings: MH1412's Avatar Moonlight and RUB-SysSec's DJI Mini 2 (github.com/RUB-SysSec/DroneSecurity).

`six-antennas-made-up.png` shows made-up data. `source/` has the parts, build.py and snapshots.js (makes pretend four-antenna files). Licence: MIT. Radio measuring by Claude; telemetry charts, joining and video link by ChatGPT. The .iqp reader was written from OpenOFDM's description of the format.
