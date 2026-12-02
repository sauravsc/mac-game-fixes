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
| [The Sims Legacy Collection](games/the-sims-legacy-collection/) | Steam (3314060) | Grey screen forever (32-bit Vulkan on macOS 26) | ✅ Works ([mvk-hostmem](tools/mvk-hostmem/)), sharp at 2880×1864 |
| [Dark Souls III](games/dark-souls-3/) | Steam (374320) | ~25 fps; soft picture with D3DMetal; can't type a name | ✅ ~53 fps sharp, D3DMetal + [d3dmetal-retina](tools/d3dmetal-retina/) |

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
  ([tools/crossover-launcher](tools/crossover-launcher/)). Results with a 13" Air
  (2880×1864):
  - **Half-Life 2**: exclusive fullscreen at 2880×1864 is sharp and scaled properly.
  - **Celeste**: sharp, fullscreen, menus scaled properly.
  - **Half-Life (25th anniversary, SDL2)**: exclusive fullscreen drew only a quarter of
    the screen. `-windowed -noborder -w 2880 -h 1800 -novid` fills the screen below the
    menu bar. 1864 doesn't fit there, and the startup video resets the size to 1440×900,
    which draws in a quarter again.
  - **Empire at War (2024 64-bit build)**: fullscreen at 2880×1864 (registry
    `HKCU\Software\Petroglyph\StarWars\Profiles\Profile0\Player`, `ScreenWidth`/
    `ScreenHeight`) is sharp, with a scaled HUD, accurate clicks and edge scrolling. At
    any other resolution, such as the 1440×900 it kept resetting to, Wine switches the
    Mac's display mode and the picture breaks (quarter screen or black). Avoid
    `windowed`: in a big window the game's pointer sits at twice the Mac pointer's
    distance from the window corner.
  - **Age of Empires II: Definitive Edition**: fullscreen at 2880×1864 is sharp, with
    accurate clicks and edge scrolling, and no changes needed. The menus are 16:9 with
    bands above and below; the game itself fills the screen. On a 13" screen, set
    Options → Interface → In-game HUD Scale 125% and Tooltip Scale 100%, untick Small
    Cursors, and move Graphics → default zoom from Zoom Out to the middle.
  - **The Sims Legacy Collection**: grey screen until
    [tools/mvk-hostmem](tools/mvk-hostmem/) is installed, then set 2880×1864 in its
    graphics options. See [its notes](games/the-sims-legacy-collection/).
  - **Mouse look runs twice as fast**: Retina doubles the mouse deltas Wine reports,
    including raw input. Measured in Half-Life 2 with `cl_showpos 1`: a 100-point move
    turned 13.2° at `sensitivity 3` (6.6° without Retina), so halve `sensitivity`.
  - A game's first launch can stop at Steam's EULA dialog, which opens in Steam's
    window, often behind other apps. After you accept it, Steam doesn't start the game;
    launch it again. The launcher waits up to 4 minutes for the game, and opening it again
    during that time only brings the waiting launcher forward, so wait for it to quit
    first.
  - Steam's Cloud Conflict dialog hides behind Steam's main window when clicked. Make
    Steam the active app first (click its window), then start the game again, and the
    dialog takes clicks.
- **Resolution changes break the picture in a Retina bottle**: when a game asks for a
  resolution other than the current one, Wine changes the Mac's display mode, and the
  game then draws into a quarter of the screen or not at all (Half-Life at 1440×900,
  Empire at War at 1440×900). Set the game to the screen's native size in pixels.
- **32-bit Vulkan games show a grey screen on macOS 26** (MoltenVK logs `Insufficient
  Memory`, `kIOGPUCommandBufferCallbackErrorOutOfMemory`): the GPU can't use the host
  memory CrossOver imports for 32-bit apps. [tools/mvk-hostmem](tools/mvk-hostmem/) maps
  ordinary MoltenVK memory there instead.
- **Direct3D 11 games are slow or soft in a Retina bottle**: CrossOver's default DXVK can be
  far slower than D3DMetal (Dark Souls III: 25 against 53 fps), but D3DMetal renders at the
  screen's point size (1440×932), so text looks jagged.
  [tools/d3dmetal-retina](tools/d3dmetal-retina/) makes it render at a chosen scale.
- **Typing does nothing in a game, but Enter and arrows work**: Alt is stuck in Wine after
  a Cmd+Tab (CrossOver maps Command to Alt). Tap Command once, or see
  [tools/release-keys](tools/release-keys/).
- **Game window opens behind other windows**: macOS won't let a Wine app bring itself
  forward. [tools/crossover-launcher](tools/crossover-launcher/) builds a launcher app
  that hands the focus over. It waits 2 s after the game window appears: handing over
  focus earlier left Half-Life 2's window without keyboard focus and under the menu bar.
  Fullscreen games can open above window level 0, and each launcher needs its own
  bundle ID (Steam launchers all run `steam.exe`, so the ID uses the game exe).
- **Steam launch options** are stored in
  `userdata/<id>/config/localconfig.vdf`. Steam overwrites that file while running,
  so shut Steam down (`steam.exe -shutdown`) before editing it.

## License

MIT. See [LICENSE](LICENSE). Third-party tools referenced here (cnc-ddraw, ffmpeg)
have their own licenses and are downloaded from their official sources.
