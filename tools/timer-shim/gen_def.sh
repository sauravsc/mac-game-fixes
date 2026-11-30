#!/bin/bash
# Regenerates ef2tm.def: our timeGetTime, everything else forwarded to the real winmm.dll.
W=$(find ~/Applications/CrossOver.app -path '*i386-windows/winmm.dll' | head -1)
{ echo "LIBRARY EF2TM.dll"; echo "EXPORTS"; echo "timeGetTime@0"
  x86_64-w64-mingw32-objdump -p "$W" | awk '/\[Ordinal\/Name Pointer\] Table/{f=1;next} f&&/^\t\[/{print $NF} f&&/^$/{exit}' |
  grep -vx timeGetTime | sed 's/.*/&=winmm.&/'; } > "$(dirname "$0")/ef2tm.def"
