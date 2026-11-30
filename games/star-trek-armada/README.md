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

## Sharper picture: Retina bottle and 1600×1200

Out of the box the game renders at 640×480 (`ARMADA.PRF`, line 5: `640 480 16`), GOG's
wrapper scales that to a 1024×768 window, and macOS doubles it again for the Retina
screen, so everything looks soft.

1. **Game resolution.** The game only offers its own list (640×480 up to 1600×1200, 16
   or 32 bit); anything else in `ARMADA.PRF` is ignored. Pick 1600×1200×32 in Options →
   Graphics Settings, or edit line 5 of `ARMADA.PRF` to `... 1600 1200 32 1 1`.
2. **Retina mode.** Wine's `HKCU\Software\Wine\Mac Driver\RetinaMode=y` draws real
   pixels. It can only be set per bottle (`winemac.drv` ignores `AppDefaults` for it),
   and in the shared GOG bottle it would halve Armada II's window. So Armada gets its
   own bottle with an APFS clone of the game folder (`cp -cR`, no extra disk space):
   ```sh
   X=~/Applications/CrossOver.app/Contents/SharedSupport/CrossOver/bin
   $X/cxbottle --bottle "Star Trek Armada" --create --template win10_64
   NB="$HOME/Library/Application Support/CrossOver/Bottles/Star Trek Armada"
   mkdir -p "$NB/drive_c/Program Files/GOG Galaxy/Games"
   cp -cR "$GAME" "$NB/drive_c/Program Files/GOG Galaxy/Games/"
   $X/wine --bottle "Star Trek Armada" reg add 'HKCU\Software\Wine\Mac Driver' /v RetinaMode /t REG_SZ /d y /f
   for d in d3d9 ddraw; do
     $X/wine --bottle "Star Trek Armada" reg add 'HKCU\Software\Wine\AppDefaults\Armada.exe\DllOverrides' /v $d /t REG_SZ /d native,builtin /f
   done
   ```
3. **Window size.** In the new bottle's `dxcfg.ini`, set `display=2048x1536@60`
   (`presentation=windowed`). That's a 1024×768-point window at full Retina pixels.
4. **Launcher.** [`tools/crossover-launcher`](../../tools/crossover-launcher) builds a
   small Mac app that starts the game in that bottle and brings its window to the
   front:
   ```sh
   tools/crossover-launcher/make_app.sh \
     "$HOME/Applications/CrossOver/Star Trek Armada (Retina)/Star Trek Armada.app" \
     "Star Trek Armada" "Star Trek Armada" 'C:\Program Files\GOG Galaxy\Games\Star Trek Armada' Armada.exe
   ```

   Add `FULLSCREEN=1` in front to start the game in macOS full screen (the launcher sets
   the window's full-screen state through the Accessibility API, so macOS asks once for
   Accessibility permission). Without it, the green window button (or the launcher
   being denied) leaves a normal window you can full-screen yourself.

The intro still plays; Esc skips it.

**Mouse speed in missions.** The d3d9 proxy scales mission mouse movement
(`ARMADA_MOUSE_GAIN`, default 1.67). The launcher passes `ARMADA_MOUSE_GAIN=2.1` through
`GAME_ENV="ARMADA_MOUSE_GAIN=2.1"` in `make_app.sh` (measured: 2.75 moved the game cursor
~1.9× as far as the Mac pointer). Synthetic test moves must be slow and continuous; big
jumps are dropped when the game re-centres the pointer.

GOG's own full screen (`display=desktop`, `presentation=application` in `dxcfg.ini`)
does fill the screen, but menu clicks don't register there. Use windowed mode plus
macOS full screen instead. In macOS full screen the window sits below the camera notch
(1440×903 points on a 13" Air), and the game is letterboxed to 4:3 inside it.

## Notes

- **Window opens behind other windows.** Started from CrossOver's shortcut, the game
  window can open behind whatever is in front (only the intro audio is noticeable).
  Current macOS doesn't let an app bring itself forward, so the launcher above hands
  the focus to the game once its window appears. With CrossOver's own shortcut, click
  the game's Dock icon.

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
