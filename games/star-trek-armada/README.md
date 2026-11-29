# Star Trek: Armada (GOG, CrossOver) — partly working

**Symptom:** Nothing visible appears after launch. The game is stuck in a crash loop:
`Logs/logfile.txt` grows by tens of MB with `ACCESS VIOLATION` blocks. The first one
is at `0x0058972F`, right after `SOD/material.SOD` is read, about 0.7 s in.

**Status:** The crash loop is fixed, and the intro movie and menus work. **Starting a
mission still hangs** after the menu fades (the process goes idle at about 0% CPU).
Not solved yet.

## Cause of the crash loop

The Storm3D engine wants the classic 4:3 modes (640×480, 800×600, 1024×768). macOS only
lists its own scaled modes, so mode setup fails and the engine dereferences a null
pointer. GOG's `ddraw.dll` wrapper renders through d3d9, so the modes only need to be
listed.

## Fix for the crash loop

Build [`tools/d3d9-modes`](../../tools/d3d9-modes), a small d3d9.dll proxy that adds
the 4:3 modes to the adapter mode list, and install it next to `Armada.exe` with
`d3d9` and `ddraw` overrides:

```sh
tools/d3d9-modes/build.sh
GAME="$HOME/Library/Application Support/CrossOver/Bottles/GOG Galaxy/drive_c/Program Files/GOG Galaxy/Games/Star Trek Armada"
cp tools/d3d9-modes/d3d9.dll "$GAME/"
WINE=~/Applications/CrossOver.app/Contents/SharedSupport/CrossOver/bin/wine
for d in d3d9 ddraw; do
  "$WINE" --bottle "GOG Galaxy" reg add 'HKCU\Software\Wine\AppDefaults\Armada.exe\DllOverrides' /v $d /t REG_SZ /d native,builtin /f
done
```

What was tested with this proxy:
- No crash in either mode (0 access violations).
- GOG windowed mode (`presentation=windowed`, `display=1024x768@60`): the intro and
  main menu draw, but **menu clicks don't register**. GOG's wrapper draws the menus
  itself over invisible input-only dialogs, so a proxy also has to remap mouse input
  into them.
- GOG's default fullscreen (`display=desktop`): black screen.

A fuller proxy that also lists the modes, remaps menu input and letterboxes a
resizable window got working menus in both modes. It isn't published here yet.

## Still open

- Choosing Single Player → Federation → *Premonitions* → O.K. fades the menu and then
  hangs. The log ends with `Program::GameSystemOpen() took 26 seconds` and nothing
  after it.
- macOS shows a "GOG GALAXY would like to access the Microphone" prompt when the GOG
  games start (CrossOver names the bottle's requests after GOG Galaxy). Armada II starts
  missions with the prompt unanswered, so it may not be the cause, but it hasn't been
  ruled out.
