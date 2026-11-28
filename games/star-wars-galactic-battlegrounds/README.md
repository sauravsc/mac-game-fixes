# Star Wars: Galactic Battlegrounds Saga (Steam)

**Symptom:** In CrossOver Steam, clicking **Play** does nothing. Steam shows the game
as running for about 3 seconds, then stops.

**Result after fix:** Play works, both intro videos play, and the game reaches the
main menu (Clone Campaigns).

## Quick fix

```sh
brew install ffmpeg
./fix.sh            # defaults to a CrossOver bottle named "Steam"
./fix.sh MyBottle   # or name your bottle
```

Then click Play in Steam. To undo the fix, run `./fix.sh --undo`.

## What was wrong

Steam doesn't start the game exe directly. Its launch command is:

```
Game\player.exe xlogo1.avi xintro.avi battlegrounds_x1.exe
```

`player.exe` is a small video player that plays two intro clips and then starts the game.

### Problem 1: the intro videos crash the player

Both clips are 320×240 **Intel Indeo 5 (IV50)** video with 16-bit PCM audio. A
`+mci,+msvideo` trace shows Wine finds the IV50 codec, but decoding fails:

```
msvideo:MSVIDEO_SendMessage (...,ICM_DECOMPRESS_BEGIN,...)  -> ICERR_INTERNAL
mci:MCI_Open Failed to open driver (MCI_OPEN_DRIVER) [0000010a], closing
seh:dispatch_exception code=eedfade
```

`0x0EEDFADE` is a Delphi exception. The player doesn't handle the error, so it exits
before starting `battlegrounds_x1.exe`. That is why nothing happens.

**Fix:** re-encode the video track to **Cinepak**, which Wine decodes with its own
built-in code, and copy the audio unchanged:

```sh
ffmpeg -i xintro.avi.iv50-backup -c:v cinepak -q:v 1 -pix_fmt rgb24 -c:a copy xintro.avi
```

The picture is slightly softer than the original, but sound and timing are the same.

### Problem 2: DirectDraw fails to initialize

With the videos skipped, the game shows:

> Could not initialize graphics system. Make sure that your video card and driver
> are compatible with DirectDraw.

This is common for Age of Empires engine games under Wine on macOS.

**Fix:** install [cnc-ddraw](https://github.com/FunkyFr3sh/cnc-ddraw), which ships
presets for `battlegrounds` and `battlegrounds_x1`:

1. Copy `ddraw.dll`, `ddraw.ini` and `Shaders/` into the game's `Game` folder.
2. In the `[ddraw]` section of `ddraw.ini`, set `renderer=gdi` and `maintas=true`
   (see problems 3 and 4 for why).
3. Add a per-exe DLL override so Wine loads it instead of its built-in ddraw:

   ```
   HKCU\Software\Wine\AppDefaults\battlegrounds_x1.exe\DllOverrides  ddraw = native,builtin
   HKCU\Software\Wine\AppDefaults\Battlegrounds.exe\DllOverrides     ddraw = native,builtin
   ```

### Problem 3: the picture is stretched to widescreen

The game renders at 4:3, but cnc-ddraw stretches it to fill the screen by default.

**Fix:** `maintas=true` in `ddraw.ini` keeps the aspect ratio and adds black bars on
the sides. The game's cnc-ddraw preset doesn't override this setting.

### Problem 4: typed text doesn't appear in text boxes

In **Options → New** (create a player), typing shows nothing in the Name box, but the
name is saved when you press OK. Reading the box with `WM_GETTEXT` confirms the text
is there:

```
child class=Edit vis=1 rect=633,450-788,467 text=[TestNameXyz]
```

The text box is a normal Win32 Edit control drawn on top of the game. With
cnc-ddraw's OpenGL renderer, the GL surface on macOS covers it.

**Fix:** `renderer=gdi` in `ddraw.ini`. Text boxes then draw normally. Because child
windows aren't scaled, the text in the box looks smaller than the rest of the menu.

### Problem 5: the cursor can't reach the screen edges to scroll the map

During a match, pushing the cursor to the bottom edge (and sometimes the left) doesn't
scroll the map. On a Mac with an **auto-hiding Dock**, pushing the real cursor to the
bottom edge makes the Dock slide up, and macOS gives the mouse to the Dock instead of
the game. **Hot Corners** do the same in the corners (on the test Mac, bottom-left
was set to Lock Screen).

Wine's macOS driver doesn't confine the real cursor to the game area either, so the
cursor can slide into the black side bars. cnc-ddraw still clamps the position to
the game's edge, so that part is harmless. Moving the cursor to the middle of the left
and bottom edges scrolled the map in testing.

**Fix:** have Wine capture the display while the game is fullscreen:

```
HKCU\Software\Wine\AppDefaults\battlegrounds_x1.exe\Mac Driver  CaptureDisplaysForFullscreen = y
```

The game window then sits at the shielding window level (`CGShieldingWindowLevel`,
2147483629) above the Dock, menu bar and Hot Corners. Cmd+Tab still switches away
and releases the display.

### Note: save/name text boxes after switching apps

The text boxes work: opening **Menu → Save** puts focus in the name box, and real
typing shows up. But if you Cmd+Tab away and come back, Windows focus returns to the
game's main window, not the box, and typing goes nowhere. **Click the box once**
after coming back.

## Testing without taking over the desktop

macOS won't let a background tool bring a Wine window to the front, and Wine ignores
`CGEventPostToPid`. To drive the menus, I built a small Win32 helper with
`i686-w64-mingw32-gcc`. It runs inside the bottle and uses `PostMessage`
(`WM_LBUTTONDOWN`/`WM_CHAR`) on the game window, while `screencapture -l <windowid>`
grabs the window even when it's covered. Mouse coordinates are in the cnc-ddraw
window's client space, which cnc-ddraw maps to game coordinates.

## Things that turned out not to matter

- `swgbg.exe`, the old LucasArts launcher in the install root, runs without showing a
  window under Wine. Steam doesn't use it, so it can be ignored.
- Running `Battlegrounds.exe` directly just relaunches through Steam
  (`steam.exe -applaunch 356500`). Set `SteamAppId=356500` to test it directly.
- Before fixing the videos, you can skip them with this Steam launch option:
  `"C:\Program Files (x86)\Steam\steamapps\common\STAR WARS - Galactic Battlegrounds Saga\Game\battlegrounds_x1.exe" %command%`.
  The game ignores the extra arguments. With the video fix, you don't need it.

## Caveats

**Verify integrity of game files** in Steam restores the original Indeo videos and may
remove cnc-ddraw. Run `fix.sh` again afterwards.

## Tested with

CrossOver 26.3, Steam build 1834920 of the game, macOS 26 on Apple Silicon.
