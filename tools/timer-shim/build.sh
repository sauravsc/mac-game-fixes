#!/bin/sh
# Builds EF2TM.dll (needs: brew install mingw-w64)
cd "$(dirname "$0")" && i686-w64-mingw32-gcc -O2 -shared -o EF2TM.dll ef2tm.c ef2tm.def -luser32 -ladvapi32 \
  -Wl,--enable-stdcall-fixup -Wl,--kill-at && echo "built $(pwd)/EF2TM.dll"
