# Mac Game Fixes

Notes and scripts for getting Windows games running on macOS (Apple Silicon) with
[CrossOver](https://www.codeweavers.com/crossover) or Wine. Each game has its own
folder with what was broken, how it was diagnosed, and how to fix it.

No game files are included here. You need your own copy of each game.

## Games

| Game | Store | Problem | Status |
|---|---|---|---|
| [Star Wars: Galactic Battlegrounds Saga](games/star-wars-galactic-battlegrounds/) | Steam (356500) | Clicking Play does nothing; DirectDraw error; stretched picture; invisible typed text; no edge scrolling | ✅ Works, intro videos included |
| [Star Trek Voyager: Elite Force](games/star-trek-elite-force/) | GOG | Stuck in a 640×480 window | ✅ Works |
| [Star Trek: Elite Force II](games/star-trek-elite-force-2/) | GOG | Black screen forever (timer overflow on long uptime) | ✅ Works ([timer shim](tools/timer-shim/)) |
| [Star Trek: Armada II](games/star-trek-armada-2/) | GOG | "No compatible Direct3D8 hardware accelerator"; grey 3D view after Cmd+Tab | ✅ Works (virtual desktop + [d3d8-windowed](tools/d3d8-windowed/)) |
| [Star Trek: Armada](games/star-trek-armada/) | GOG | Crash loop at startup; mission start hangs | ✅ Works (4:3 mode proxy + [timer shim](tools/timer-shim/)); sharp at 1600×1200 in its own Retina bottle |

## Tested setup

- MacBook with Apple Silicon, macOS 26
- CrossOver 26.3, Steam (Windows version) in a bottle named `Steam`, GOG Galaxy in a bottle named `GOG Galaxy`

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
- **Old games that use `timeGetTime`/`GetTickCount` hang or freeze** on a Mac that has
  been up more than about 24.8 days: the millisecond counter passes 2³¹ and goes
  negative in signed math. Reboot, or use [tools/timer-shim](tools/timer-shim/) to
  start the game's clock at zero.
- **Games that need 640×480/800×600/1024×768** fail because macOS only lists its scaled
  modes. For a d3d9 path, [tools/d3d9-modes](tools/d3d9-modes/) adds the 4:3 modes. For
  d3d8/ddraw games, a Wine virtual desktop (`AppDefaults\<exe>\Explorer\Desktop`) lists
  them too. Wine ignores that setting when a launcher such as CrossOver's app shortcut
  passes its own desktop; [tools/timer-shim](tools/timer-shim/) also enforces it.
- **Fullscreen Direct3D 8 games that go grey or black after Cmd+Tab**: Wine minimizes
  them and marks the device lost, and some games never recover from the Reset.
  [tools/d3d8-windowed](tools/d3d8-windowed/) creates the device windowed so it can't
  be lost.
- **Menu cursor too fast in a Retina bottle** (Quake-style engines that read cursor
  deltas): [tools/timer-shim](tools/timer-shim/) can scale only the movement the menus
  get (`GameShim\UIMouseScale`), so mouse look keeps full precision. Scaling every
  cursor read (`GameShim\MouseScale`) also works but makes slow turns step.
- **Tiny HUD at Retina resolution** (Elite Force II): [tools/ef2-hud](tools/ef2-hud/)
  builds a pk3 that lets the HUD scale with the screen.
- **Blurry old games on a Retina Mac**: Wine draws at half resolution unless the
  bottle has `Mac Driver\RetinaMode=y` (per bottle only). Give a game its own bottle
  (APFS-clone the game folder) if other apps in the bottle can't take it.
- **Steam games in Retina**: clone the Steam bottle (`cp -cR`, free on APFS; the Steam
  login carries over), set `RetinaMode=y` in the clone, and start games from launchers
  made with `GAME_ARGS="-applaunch <appid>" WAIT_FOR=<game.exe>`
  ([tools/crossover-launcher](tools/crossover-launcher/)). Half-Life (25th anniversary,
  SDL2) drew only the bottom-left quarter in exclusive fullscreen at 2880×1864;
  `-windowed -noborder -w 2880 -h 1864` fills the screen, and its HUD then uses the
  2560-wide sprite set.
- **Game window opens behind other windows**: macOS won't let a Wine app bring itself
  forward. [tools/crossover-launcher](tools/crossover-launcher/) builds a launcher app
  that hands the focus over.
- **Steam launch options** are stored in
  `userdata/<id>/config/localconfig.vdf`. Steam overwrites that file while running,
  so shut Steam down (`steam.exe -shutdown`) before editing it.

## License

MIT. See [LICENSE](LICENSE). Third-party tools referenced here (cnc-ddraw, ffmpeg)
have their own licenses and are downloaded from their official sources.
