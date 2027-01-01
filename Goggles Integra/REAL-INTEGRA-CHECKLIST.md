# Checklist for a real Goggles Integra

This emulator was made without an Integra. Where nobody had published a fact, we used the one from Goggles 2, 3 or N3. This list is what a real Integra can tell us, most useful first. **Parts 1 to 4 are what matters. The rest is a bonus.**

- Every command only reads. Nothing is installed, changed or restarted.
- They are typed in `adb shell` on the goggles. "Permission denied" means root is needed; just note that, it is an answer too.
- "No such file" is also a useful answer.
- **Please don't post** serial numbers, a full `getprop`, a full `dmesg`, or DJI's files themselves. Names and sizes are enough.
- Send the answers in an [issue](https://github.com/zeddicusrl/goggles-of-freedom-emulators-/issues) or on Discord, in any form. Half a list is fine.

Firmware matters, so please say which one is on it. What we know comes from 01.11.0000.

## The four main ones

### 1. Build number

- [ ] Done

```
getprop ro.dji.build.version
getprop ro.build.version.incremental
getprop ro.product.device
```

We guessed `10.00.81.98` for the first. The other two should be `39158` and `e3t_zv901`, if the firmware is the same.

### 2. Buttons

- [ ] The list of input devices
- [ ] The code of each button

```
getevent -lp
```

Then start this one, press each button once, in the order of the table, and stop it with Ctrl+C:

```
getevent -l
```

| Button | We guessed: device | We guessed: code |
|---|---|---|
| 5D up | `event3`, `omc_keys` | 108, `KEY_DOWN` (yes, reversed) |
| 5D down | `event3`, `omc_keys` | 103, `KEY_UP` |
| 5D left | `event3`, `omc_keys` | 106, `KEY_RIGHT` |
| 5D right | `event3`, `omc_keys` | 105, `KEY_LEFT` |
| 5D pressed in | `event0`, `gpio-keys` | 28, `KEY_ENTER` |
| Back | `event0`, `gpio-keys` | 158, `KEY_BACK` |
| Any other button | none | none |

These are the ones of Goggles 3 and N3. On Goggles 2, Back is 202.

### 3. The radio's USB numbers

- [ ] Done

```
for d in /sys/bus/usb/devices/*; do [ -f $d/idVendor ] && echo "${d##*/} $(cat $d/idVendor):$(cat $d/idProduct) interfaces $(cat $d/bNumInterfaces)"; done
```

We guessed `2ca3:5002` with 11 interfaces while it runs, as on Goggles 2.

### 4. Where your mod installs

- [ ] The folder, and whether it is the same as on Goggles 2
- [ ] How it is started at power-on, if it is

No command. We guessed `/data`, nothing in `/vendor`, and a start through the saved command in `/cache/upgrade_test`. To see which disks can be written to, and how full they are:

```
mount | grep -E ' /(system|vendor|data|cache|blackbox) '
df -h /data /cache /vendor
```

## Bonus, if you have the time

### 5. Radio, once your mod talks to it

- [ ] USB numbers while it is being loaded (we guessed `2ca3:0040`)
- [ ] The shell's interface (we guessed 6) and the samples' interface (we guessed 10)
- [ ] The reset line (we guessed `gpio0`)
- [ ] Does `pigeon_raw4` give four antennas, as on Goggles 2?
- [ ] Seconds from reset until it answers again

No command, your mod knows best. Just tell us what differs from Goggles 2.

### 6. Radio files, names and sizes only

- [ ] Done

```
ls -l /vendor/modem_firmware/pigeon /cali/sdr/nvram
```

We know of `normal.img`, `cp.img`, `bootarea.img` (188,416 bytes), `info.img` and `amt.bin` in the first folder. The second is a guess.

### 7. Screen and video devices

- [ ] Done

```
ls -l /dev/ion* /dev/dji_display /dev/vdec*
```

We guessed `/dev/ion`, `/dev/dji_display` and `/dev/vdec0`. If your mod reads the panel's timing: Goggles 2 has 237600 kHz, 1920 2040 2084 2135, 1080 1096 1098 1112 (100.08 Hz). Is it the same here? And are the menu on layer 5 and the video on layer 4?

### 8. DJI's programs

- [ ] Done

```
ps -A -o NAME | grep dji_ | sort
for p in dji.glasses_service dji.audio_service dji.sdrs_agent_service sys.usb.config; do echo "$p = $(getprop $p)"; done
```

We guessed `dji_glasses`, `dji_audio`, `dji_hdvt_gnd` and `dji_sdrs_agent`, `1` for the three services, and `rndis,mass_storage,bulk,acm` for USB.

### 9. Kernel and memory

- [ ] Done

```
uname -r
grep MemTotal /proc/meminfo
getenforce
cat /sys/devices/system/cpu/cpu0/cpufreq/scaling_available_frequencies
```

Goggles 2 has kernel 4.9 and 512 MB. The emulator can't copy these, but the readme can warn about them.

## What happens with the answers

They go into the next update of the Goggles Integra emulator, and the [list of guesses](../source/integra/README.md#what-is-confirmed-and-what-is-a-guess) gets shorter. Whoever sends them is named there, or not, as they like. Thank you!
