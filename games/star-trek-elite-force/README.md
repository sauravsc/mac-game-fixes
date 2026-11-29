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

## Notes

- During testing `r_gamma` changed from 1 to 0.5 (cause not pinned down; possibly a
  stray click on the first-run brightness screen). If the picture looks washed out,
  reset it in the console with `r_gamma 1`.
- The game minimizes when it loses focus. Cmd+Tab back to it.
