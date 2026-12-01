#!/bin/sh
# Builds libmvkhostmem.dylib (x86_64, as CrossOver's Wine runs under Rosetta 2)
cd "$(dirname "$0")" && clang -arch x86_64 -O2 -dynamiclib -o libmvkhostmem.dylib mvkhostmem.c && echo "built $(pwd)/libmvkhostmem.dylib"
