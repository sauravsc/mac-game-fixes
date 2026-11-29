#!/usr/bin/env python3
"""Point a game exe's WINMM.dll import at EF2TM.dll (same length, so a plain byte swap).
Usage: patch_exe.py path/to/EF2.exe   (keeps a copy as EF2.exe.orig)"""
import shutil, sys
p = sys.argv[1]
d = open(p, 'rb').read()
if b'EF2TM.dll\x00' in d:
    sys.exit('already patched')
n = d.count(b'WINMM.dll\x00')
if n != 1:
    sys.exit(f'expected exactly one WINMM.dll import name, found {n}')
shutil.copy2(p, p + '.orig')
open(p, 'wb').write(d.replace(b'WINMM.dll\x00', b'EF2TM.dll\x00'))
print('patched', p)
