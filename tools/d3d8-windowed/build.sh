#!/bin/sh
# Builds d3d8.dll (needs: brew install mingw-w64)
cd "$(dirname "$0")" && i686-w64-mingw32-gcc -O2 -shared -o d3d8.dll d3d8windowed.c d3d8.def \
  -lgdi32 -luser32 -ladvapi32 -Wl,--enable-stdcall-fixup -Wl,--kill-at && echo "built $(pwd)/d3d8.dll"
