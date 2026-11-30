# Star Trek Voyager: Elite Force (GOG, CrossOver)

**Symptom:** The game runs in a small 640×480 window in the top-left corner instead of
fullscreen. The log shows the mode switch failing:

```
err:system:NtUserChangeDisplaySettings Changing (null) display settings returned -2.
```

**Result after fix:** Fullscreen at the Mac's native resolution. The intro, the menus,
the "The Rescue" opening cutscene and the start of the first mission all work: walking,
mouse look, firing, the console (text entry), sound, and a clean quit.

## Cause

The saved config asks for `r_mode 3` (640×480) with a custom 1600×1024. Neither is a
mode macOS offers. Wine only lists the panel's scaled modes (for example 1440×932), so
the switch fails and the game falls back to a window.

## Fix

In `BaseEF/efconfig.cfg` (single player) and `BaseEF/hmconfig.cfg` (Holomatch), set:

```
seta r_mode "-1"
seta r_customwidth "1440"
seta r_customheight "932"
seta r_fullscreen "1"
```

Use your own screen size in points. The game rewrites these files on exit but keeps
the values.

## Full Retina resolution (2880×1864) and desktop-speed mouse

With `Mac Driver\RetinaMode=y` Wine lists the panel's real pixel modes (up to
2880×1864 on a 13" Air). Since that setting is per bottle, the game runs in a separate
bottle ("Star Trek Retina", APFS clone of the game folder, plus the
`HKLM\Software\Wow6432Node\Activision` keys exported from the GOG bottle).

- `BaseEF/efconfig.cfg` / `hmconfig.cfg`: `r_customwidth "2880"`, `r_customheight "1864"`,
  plus `r_picmip "0"`, `r_textureMode "GL_LINEAR_MIPMAP_LINEAR"`, 32-bit colour/textures.
- **Mouse.** The engine reads the mouse as GetCursorPos() minus the point it last
  warped to. In a Retina bottle those are pixels, and the menu scales them again, so the
  menu cursor ran about 4.5× faster than the Mac pointer. The
  [timer shim](../../tools/timer-shim) now has an optional mouse scale:
  ```
  HKCU\Software\Wine\AppDefaults\stvoy.exe\GameShim    MouseScale = 0.24
  HKCU\Software\Wine\AppDefaults\stvoyHM.exe\GameShim  MouseScale = 0.24
  ```
  with `EF2TM.dll` installed and `stvoy.exe`/`stvoyHM.exe` patched by `patch_exe.py`.
  The menu cursor then tracks the Mac pointer (measured ~96%). `sensitivity` is set to 10
  so mouse look keeps its old speed. Aim for the middle of menu buttons; the cursor tip
  is drawn a little above where it clicks.
- Launchers from [tools/crossover-launcher](../../tools/crossover-launcher) start the
  game in that bottle and bring it to the front.

## Notes

- During testing `r_gamma` changed from 1 to 0.5 (cause not pinned down; possibly a
  stray click on the first-run brightness screen). If the picture looks washed out,
  reset it in the console with `r_gamma 1`.
- The game minimizes when it loses focus. Cmd+Tab back to it.
