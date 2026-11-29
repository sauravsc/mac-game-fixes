#!/bin/sh
# Builds d3d9.dll (needs: brew install mingw-w64)
cd "$(dirname "$0")" && i686-w64-mingw32-gcc -O2 -shared -o d3d9.dll d3d9modes.c -Wl,--kill-at && echo "built $(pwd)/d3d9.dll"
