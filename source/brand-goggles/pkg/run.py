"""What the START files run: makes the disks the first time, then starts the goggles. SPDX: MIT"""
import os, sys, traceback
H = os.path.dirname(os.path.abspath(__file__)); sys.path.insert(0, H); TOP = os.path.dirname(H)
import disks, emu
try:
    disks.main(); a = sys.argv[1:]; a = (['--model', a[0]] + a[1:]) if a and not a[0].startswith('-') else a
    sys.argv = ['emulator', os.path.join(TOP, 'my-goggles'), '--card', os.path.join(TOP, 'sd-card'), '--settings', os.path.join(TOP, 'settings.txt')] + a; emu.main()
except SystemExit as x:
    if x.code not in (None, 0): print(x.code)
except Exception: traceback.print_exc(); print('\nSomething went wrong. The lines above say what; a picture of them helps whoever fixes it.')
