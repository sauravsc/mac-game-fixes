#!/bin/sh
# Builds libd3dmetalretina.dylib (x86_64: CrossOver's Wine runs under Rosetta 2).
# It re-exports CrossOver's real libd3dshared.dylib, found in ~/Applications or /Applications.
cd "$(dirname "$0")"
REAL="$HOME/Applications/CrossOver.app/Contents/SharedSupport/CrossOver/lib64/apple_gptk/external/libd3dshared.dylib"
[ -f "$REAL" ] || REAL="/Applications/CrossOver.app/Contents/SharedSupport/CrossOver/lib64/apple_gptk/external/libd3dshared.dylib"
clang -arch x86_64 -O2 -fobjc-arc -dynamiclib -o libd3dmetalretina.dylib d3dmetalretina.m \
  -framework AppKit -framework QuartzCore -Wl,-reexport_library,"$REAL" -Wl,-rpath,"$(dirname "$REAL")"
