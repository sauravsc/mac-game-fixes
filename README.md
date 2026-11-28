# Mac Game Fixes

Notes and scripts for getting Windows games running on macOS (Apple Silicon) with
[CrossOver](https://www.codeweavers.com/crossover) or Wine. Each game has its own
folder with what was broken, how it was diagnosed, and how to fix it.

No game files are included here. You need your own copy of each game.

## Games

| Game | Store | Problem | Status |
|---|---|---|---|
| [Star Wars: Galactic Battlegrounds Saga](games/star-wars-galactic-battlegrounds/) | Steam (356500) | Clicking Play does nothing; DirectDraw error; stretched picture; invisible typed text; no edge scrolling | ✅ Works, intro videos included |

## Tested setup

- MacBook with Apple Silicon, macOS 26
- CrossOver 26.3, Steam (Windows version) installed in a bottle named `Steam`

## General debugging approach

These steps found the problems documented here and work for most games:

1. **Check what Steam actually launches.** Steam's `logs/console_log.txt` (inside the
   bottle's `Program Files (x86)/Steam`) shows the exact command line and when the
   process exits. The exe Steam starts is often a launcher or video player, not the game.
2. **Run that command yourself with logging.** CrossOver's `wine` accepts
   `--bottle <name>`, `--cx-log <file>` and `--debugmsg <channels>`:

   ```sh
   WINE=~/Applications/CrossOver.app/Contents/SharedSupport/CrossOver/bin/wine
   "$WINE" --bottle Steam --cx-log /tmp/game.log --debugmsg +seh,+process,err+all \
     --workdir 'C:\path\to\game' 'C:\path\to\game\game.exe'
   ```

   Useful channels: `+seh` (exceptions), `+process` (child launches), `+loaddll`,
   `+mci,+msvideo` (old AVI video playback), `+ddraw`.
3. **Steam DRM games relaunch through Steam.** If the game exe starts
   `steam.exe -applaunch <id>` and exits, set `SteamAppId=<id>` in the environment
   to run it directly.
4. **Look for hidden error dialogs.** Wine windows can open behind Terminal. Listing
   windows with CoreGraphics (`CGWindowListCopyWindowInfo`) and capturing them with
   `screencapture -l <windowid>` shows error boxes you would otherwise miss.

## Common fixes

- **Old DirectDraw games** (Age of Empires engine and similar) often fail with
  "Could not initialize graphics system". [cnc-ddraw](https://github.com/FunkyFr3sh/cnc-ddraw)
  fixes most of them: put `ddraw.dll` next to the game exe and set a `ddraw`
  DLL override to `native,builtin`. On macOS, use `renderer=gdi` if text boxes or
  other Windows controls are invisible (the OpenGL surface covers them), and
  `maintas=true` to keep 4:3 games from stretching.
- **Auto-hiding Dock or Hot Corners steal the mouse** at screen edges in fullscreen
  games. Set `CaptureDisplaysForFullscreen=y` under
  `HKCU\Software\Wine\AppDefaults\<game>.exe\Mac Driver` so Wine captures the display.
- **Intel Indeo (IV50/IV41) videos** don't decode in current Wine/CrossOver.
  Re-encoding them to Cinepak with ffmpeg keeps the same AVI container and PCM
  audio, and Wine plays Cinepak with its built-in decoder.
- **Steam launch options** are stored in
  `userdata/<id>/config/localconfig.vdf`. Steam overwrites that file while running,
  so shut Steam down (`steam.exe -shutdown`) before editing it.

## License

MIT. See [LICENSE](LICENSE). Third-party tools referenced here (cnc-ddraw, ffmpeg)
have their own licenses and are downloaded from their official sources.
