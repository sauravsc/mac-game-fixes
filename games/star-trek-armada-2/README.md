# Star Trek: Armada II (GOG, CrossOver)

**Symptoms:**
1. At startup the game shows *"Graphics initialization failed. No compatible Direct3D8
   hardware accelerator detected"* and Wine's crash dialog appears.
2. After switching away (Cmd+Tab) during a mission and coming back, the 3D battle view
   stays grey while the HUD still draws.

**Result after the fixes:** The intro movies, menus, Options, the first Federation
mission ("Invasion") with its opening cutscene and briefing, ship selection, move
orders (right-click), map scrolling (arrow keys), combat, sound and chat text entry all
work. The game starts from the CrossOver shortcut. Switching away and back, or hiding
and unhiding the game, keeps the 3D view (tested six times in a row). The game runs in a
window that resizes to each mode it uses (800×600 menus, 1024×768 missions).

## 1. Startup error: missing 4:3 display modes

The game insists on a classic 4:3 display mode (640×480 / 800×600 / 1024×768). macOS
only reports its own scaled modes, so no acceptable mode exists.

A Wine virtual desktop lists the standard modes:

```
HKCU\Software\Wine\AppDefaults\Armada2.exe\Explorer   Desktop = Armada2
HKCU\Software\Wine\Explorer\Desktops                  Armada2 = 1024x768
```

```sh
WINE=~/Applications/CrossOver.app/Contents/SharedSupport/CrossOver/bin/wine
"$WINE" --bottle "GOG Galaxy" reg add 'HKCU\Software\Wine\AppDefaults\Armada2.exe\Explorer' /v Desktop /t REG_SZ /d Armada2 /f
"$WINE" --bottle "GOG Galaxy" reg add 'HKCU\Software\Wine\Explorer\Desktops' /v Armada2 /t REG_SZ /d 1024x768 /f
```

### The setting is ignored when CrossOver's shortcut starts the game

Starting `Armada2.exe` with `wine` directly works with the setting above. Starting it
from the CrossOver app shortcut still gives the Direct3D8 error (GOG Galaxy's Play
button probably does too; not tested).
The launcher hands the game its own desktop, and Wine only applies the per-app
`Explorer\Desktop` setting when no desktop is inherited (`winstation_init` in
`dlls/win32u/winstation.c`).

Fix: the [timer shim](../../tools/timer-shim) now also enforces that setting. At load
it reads `AppDefaults\<exe>\Explorer\Desktop` and moves the main thread to that
desktop before the game creates any window. The game also imports `timeGetTime`, so it
gets the timer fix too:

```sh
tools/timer-shim/build.sh
GAME="$HOME/Library/Application Support/CrossOver/Bottles/GOG Galaxy/drive_c/Program Files/GOG Galaxy/Games/Star Trek Armada II"
cp tools/timer-shim/EF2TM.dll "$GAME/"
python3 tools/timer-shim/patch_exe.py "$GAME/Armada2.exe"   # keeps Armada2.exe.orig
```

## 2. Grey 3D view after switching away: lost Direct3D device

When a fullscreen Direct3D 8 game loses focus, Wine (wined3d) minimizes its window and
marks the device lost. When the game comes back it calls `Reset`, but doesn't rebuild
its 3D scene, so only the HUD draws.

Fix: [`tools/d3d8-windowed`](../../tools/d3d8-windowed), a d3d8.dll proxy that creates
the device windowed instead. It first switches the virtual desktop to the requested
size and fills it with the game window, so it still looks fullscreen. A windowed device
is never lost, and the game no longer minimizes when it loses focus.

```sh
tools/d3d8-windowed/build.sh
mv "$GAME/d3d8.dll" "$GAME/d3d8.dll.gog"   # GOG's own d3d8.dll, kept as a backup
cp tools/d3d8-windowed/d3d8.dll "$GAME/"
"$WINE" --bottle "GOG Galaxy" reg add 'HKCU\Software\Wine\AppDefaults\Armada2.exe\DllOverrides' /v d3d8 /t REG_SZ /d native,builtin /f
```

## Sharper: 1600×1200 in a Retina window

The game's own list tops out at 1600×1200×32 (choose it in Options → Graphics
Settings, or `ARMADA.PRF` line 5). In the Retina bottle the virtual desktop is set to
2048×1536 pixels (a 1024×768-point window). The game would otherwise shrink its window
to each resolution (800×600 menus in a corner), so `d3d8-windowed` has a mode that keeps
the window at that size and stretches everything into it:

```
HKCU\Software\Wine\AppDefaults\Armada2.exe\GameShim   KeepDesktop = y
HKCU\Software\Wine\AppDefaults\Armada2.exe\GameShim   WindowSize  = 2048x1536
HKCU\Software\Wine\Explorer\Desktops                   Armada2     = 2048x1536
```

It stretches the Direct3D frame (Present with a destination rectangle) and the GDI
front-end: the menu windows, their dialogs and controls are resized to match, their
drawing gets a scaling transform (`SetDIBitsToDevice` becomes `StretchDIBits`), and mouse
coordinates are converted back to game pixels. Clicks, drag-select and move orders land
exactly under the Mac pointer.

## Notes

- GOG ships a `d3d8.dll` that is a WineD3D build. Wine treats it as builtin and loads
  its own d3d8 in its place, so it was never used. Forcing GOG's file to load
  (`d3d8=native`), with or without a mode proxy, crashed in the wrapper (`0x19002898`)
  and then looped on access violations at `0x64FB51`.
- A GOG Galaxy "Verify / Repair" restores `Armada2.exe` and GOG's `d3d8.dll`. Redo the
  steps above afterwards.
