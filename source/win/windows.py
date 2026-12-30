"""What START.bat runs: makes the disks the first time, then starts the goggles with the zips in the mods folder. SPDX: MIT"""
import os, sys, traceback
H = os.path.dirname(os.path.abspath(__file__)); sys.path.insert(0, H); TOP = os.path.dirname(H)
import g3emu, g3setup
try:
    g3setup.main(); sys.argv = ['g3emu', os.path.join(TOP, 'my-goggles'), '--mods', os.path.join(TOP, 'mods'), '--files', os.path.join(TOP, 'files'), '--settings', os.path.join(TOP, 'settings.txt')] + sys.argv[1:]; g3emu.main()
except SystemExit as x:
    if x.code not in (None, 0): print(x.code)
except Exception as x:
    traceback.print_exc(); print('\nSomething went wrong. The lines above say what; a picture of them helps whoever fixes it.')
