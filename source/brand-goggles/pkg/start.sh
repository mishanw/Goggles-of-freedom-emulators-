#!/bin/sh
# Starts the emulator: sh start.sh @MODELS@     The first time it downloads Linux (100 MB) from Ubuntu.
cd "$(dirname "$0")" || exit 1; mkdir -p sd-card
command -v qemu-system-aarch64 >/dev/null || { echo "First: sudo apt install qemu-system-arm qemu-system-gui python3"; exit 1; }
exec python3 emulator/run.py "$@"
