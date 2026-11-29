# Star Trek: Armada II (GOG, CrossOver)

**Symptom:** At startup the game shows *"Graphics initialization failed. No compatible
Direct3D8 hardware accelerator detected"* and Wine's crash dialog appears.

**Result after fix:** The intro movies, menus, Options, the first Federation mission
("Invasion") with its in-engine opening cutscene and briefing, ship selection
(drag-select), move orders (right-click), map scrolling (arrow keys), combat, sound and
chat text entry all work. The game runs in a window that resizes to each mode it uses
(800×600 menus, 1024×768 missions).

## Cause

The game insists on a classic 4:3 display mode (640×480 / 800×600 / 1024×768). macOS
only reports its own scaled modes, so no acceptable mode exists.

Things that did **not** help:
- GOG's `d3d8.dll` wrapper (`dxcfg`), with or without a d3d9 proxy that adds the 4:3
  modes: it crashes in the wrapper (`0x19002898`) and the game then spins in an
  exception loop (100,000+ access violations at `0x64FB51`).

## Fix: a Wine virtual desktop for Armada2.exe

A virtual desktop lists the standard modes, and Wine's own d3d8 works with it. Keep
GOG's `d3d8.dll` **unused** (no `d3d8` override, so Wine's builtin d3d8 loads).

```
HKCU\Software\Wine\AppDefaults\Armada2.exe\Explorer   Desktop = Armada2
HKCU\Software\Wine\Explorer\Desktops                  Armada2 = 1024x768
```

```sh
WINE=~/Applications/CrossOver.app/Contents/SharedSupport/CrossOver/bin/wine
"$WINE" --bottle "GOG Galaxy" reg add 'HKCU\Software\Wine\AppDefaults\Armada2.exe\Explorer' /v Desktop /t REG_SZ /d Armada2 /f
"$WINE" --bottle "GOG Galaxy" reg add 'HKCU\Software\Wine\Explorer\Desktops' /v Armada2 /t REG_SZ /d 1024x768 /f
```

## Known issue

After the window was hidden and restored twice during testing, the 3D battle view
stayed grey (the HUD still drew). Opening and closing the in-game menu didn't bring it
back. Saving and reloading, or restarting, is the workaround. Cmd+Tab once and back
worked fine.
