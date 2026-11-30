# Star Trek: Armada (GOG, CrossOver)

**Symptoms:**
1. Nothing visible appears after launch. The game is stuck in a crash loop:
   `Logs/logfile.txt` grows by tens of MB with `ACCESS VIOLATION` blocks. The first one
   is at `0x0058972F`, right after `SOD/material.SOD` is read.
2. Once that is fixed, the intro and menus work, but **starting a mission hangs** after
   the menu fades (the log ends with `Program::GameSystemOpen() took 26 seconds`).

**Result after both fixes:** The intro, the menus, and the first Federation mission
(*Premonitions*) with its opening cutscene and objectives all work. Ship selection
(left-click), move orders (right-click), map scrolling (arrow keys), chat text entry
(Enter) and sound were tested. The game log shows no exceptions.

## 1. Crash loop: missing 4:3 display modes

The Storm3D engine wants the classic 4:3 modes (640×480, 800×600, 1024×768). macOS only
lists its own scaled modes, so mode setup fails and the engine dereferences a null
pointer. GOG's `ddraw.dll` wrapper renders through d3d9, so a d3d9.dll proxy that adds
the modes to the adapter mode list is enough to stop the crash.

[`tools/d3d9-modes`](../../tools/d3d9-modes) is a minimal proxy that does this:

```sh
tools/d3d9-modes/build.sh
GAME="$HOME/Library/Application Support/CrossOver/Bottles/GOG Galaxy/drive_c/Program Files/GOG Galaxy/Games/Star Trek Armada"
cp tools/d3d9-modes/d3d9.dll "$GAME/"
WINE=~/Applications/CrossOver.app/Contents/SharedSupport/CrossOver/bin/wine
for d in d3d9 ddraw; do
  "$WINE" --bottle "GOG Galaxy" reg add 'HKCU\Software\Wine\AppDefaults\Armada.exe\DllOverrides' /v $d /t REG_SZ /d native,builtin /f
done
```

Limits of the minimal proxy:
- GOG windowed mode (`dxcfg.ini`: `presentation=windowed`, `display=1024x768@60`): the
  intro and main menu draw, but **menu clicks don't register**. GOG's wrapper draws the
  menus itself over invisible input-only dialogs, so a proxy also has to remap mouse
  input into them.
- GOG's default fullscreen (`display=desktop`): black screen.

The tested setup used a fuller proxy (from a separate, unpublished project) that also
remaps menu input and letterboxes a resizable window, with GOG windowed mode at
1024×768.

## 2. Mission hang: the Mac has been up too long (timer overflow)

Same cause as [Elite Force II](../star-trek-elite-force-2): the game keeps
`timeGetTime()` (milliseconds since boot) in a signed 32-bit int, which goes negative
after about 24.8 days of uptime. The test Mac had been up for 243 days. Rebooting the
Mac also fixes it, for about 24 days.

Fix: the [timer shim](../../tools/timer-shim), which makes the game's clock start near
zero:

```sh
tools/timer-shim/build.sh
cp tools/timer-shim/EF2TM.dll "$GAME/"
python3 tools/timer-shim/patch_exe.py "$GAME/Armada.exe"   # keeps Armada.exe.orig
```

> Armada also imports `PlaySoundA` and other WINMM functions. An early shim that only
> exported the functions Elite Force II uses crashed at the main menu
> (`unimplemented function EF2TM.dll.PlaySoundA`). The shim now forwards every winmm
> export.

With the shim, `GameSystemOpen` finishes in a few seconds instead of hanging.

## Notes

- To skip the intro movie on every start, rename `animations/STIntro.bik` (for example
  to `STIntro.bik.off`). The game goes straight to the main menu. Rename it back to see
  the intro again; "Replay Intro" needs it. The `-nointro` switch isn't a substitute:
  it also skips the menus and jumps into the last mission.

- In missions the game re-centres the hidden Mac pointer every frame and only reads
  relative movement, so the game's own cursor is the one to watch.
- Don't run the game with heavy Wine debug logging (`+seh` etc.). It writes hundreds of
  MB and slows the game so much that clicks seem to be ignored.
- macOS may show a "GOG GALAXY would like to access the Microphone" prompt (CrossOver
  names the bottle's requests after GOG Galaxy). Missions start with it unanswered; the
  game doesn't need the microphone.
- A GOG Galaxy "Verify / Repair" restores the original `Armada.exe` and may remove the
  proxy. Redo the steps above afterwards.
