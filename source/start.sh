#!/bin/sh
# Starts the emulator: sh start.sh     The first time it makes the disks (350 to 530 MB to download). Mods' zips go into the folder mods.
cd "$(dirname "$0")" || exit 1; mkdir -p mods files
command -v qemu-system-aarch64 >/dev/null || { echo "First: sudo apt install qemu-system-arm qemu-system-gui e2fsprogs binutils unzip curl python3"; exit 1; }
[ -f disks/kernel ] || sh setup.sh || exit 1
exec python3 g3emu.py my-goggles --mods mods --files files --settings settings.txt "$@"
