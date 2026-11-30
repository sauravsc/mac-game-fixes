# Star Trek: Elite Force II (GOG, CrossOver)

**Symptom:** The game starts with a black screen and never gets past it. Audio may
play, and the console log stops at `Loading inventory...`. The process uses about
40% CPU indefinitely.

**Result after fix:** The intro movies play, the menus work, and Mission 1 ("End Game
– Borg Sphere") plays with its prologue and in-engine cutscenes. Mouse look, WASD,
firing, the console (text entry) and quitting all tested OK at 1440×932.

## Cause: the Mac has been up too long (timer overflow)

The engine stores `timeGetTime()` (milliseconds since boot) in a **signed** 32-bit
int. After about 24.8 days of uptime the value passes 2³¹ and goes negative, so the
game's frame timing breaks and it never advances. The test Mac had been up for
243 days (`timeGetTime()` ≈ 3.86 billion).

How it was found:
- Skipping the movies (`+set com_introplayed 1`) didn't help, so the RoQ player
  wasn't at fault.
- An OpenGL trace showed the game swapping frames, so the renderer ran but drew
  nothing new.
- `rdtsc` and `QueryPerformanceCounter` were correct (1000 MHz under Rosetta).
- `uptime` showed 243 days. The game imports `timeGetTime` and `GetTickCount`, and
  the trouble started past the 2³¹ ms mark.

Rebooting the Mac also fixes it, for about 24 days.

## Fix: a timer shim that starts the clock at zero

[`tools/timer-shim`](../../tools/timer-shim) builds `EF2TM.dll`. It exports the same
WINMM functions the game uses. `timeGetTime` returns time since the game started
(plus 10 s), and the shim patches the exe's `GetTickCount` import the same way. Every
other winmm export is forwarded to the real `winmm.dll`.

```sh
brew install mingw-w64
tools/timer-shim/build.sh
GAME="$HOME/Library/Application Support/CrossOver/Bottles/GOG Galaxy/drive_c/Program Files/GOG Galaxy/Games/Star Trek Elite Force II"
cp tools/timer-shim/EF2TM.dll "$GAME/"
python3 tools/timer-shim/patch_exe.py "$GAME/EF2.exe"   # keeps EF2.exe.orig
```

`patch_exe.py` renames the exe's `WINMM.dll` import to `EF2TM.dll`, a same-length
byte swap. To undo, restore `EF2.exe.orig`. A GOG Galaxy "Verify / Repair" also
restores the original exe.

> The first shim only exported `timeGetTime`/`timeBeginPeriod`, and the game crashed
> on quit (`unimplemented function EF2TM.dll.timeEndPeriod`). The shim now forwards
> every winmm export (`gen_def.sh` regenerates the list from CrossOver's winmm.dll), so
> the same DLL also works for other games such as [Armada](../star-trek-armada).

## Resolution

The game started in a 640×480 window. Add to `base/crossover.cfg` (the per-user
config):

```
seta r_mode "-1"
seta r_customwidth "1440"
seta r_customheight "932"
seta r_fullscreen "1"
```

Use your Mac's resolution in "looks like" points (`system_profiler SPDisplaysDataType`
shows the Retina pixels; divide by 2).

## Full Retina resolution (2880×1864)

In the separate Retina bottle (see [Elite Force](../star-trek-elite-force)),
`base/crossover.cfg` uses `r_customwidth "2880"` / `r_customheight "1864"`. The menu
cursor already follows the Mac pointer 1:1 (this engine uses absolute positions), but
it's drawn at its original size, so it looks small. `sensitivity` is halved (2.5) because
Retina doubles the mouse deltas used for mouse look. Replacing `sysimg/2d/mouse_arrow`
with a larger image in a pk3 had no effect.

### HUD

The in-game HUD (health, ammo, radar, comm portrait, subtitles) stays at its original
pixel size, about a ninth of the screen width at 2880×1864. Its menus (`ui/*.urc` in
`locpak1.pk3`) are marked `noresize`, while the main menus scale with the resolution.
[`tools/ef2-hud`](../../tools/ef2-hud) builds `base/zzz_retina_hud.pk3`, which overrides
those menus:

```sh
python3 tools/ef2-hud/make_hud_pk3.py "$GAME/base"
```

- `noresize` removed, so the HUD scales like the menus (about 3.2× here, roughly the size
  it had at 800×600).
- The engine scales x and y separately (about 3.66 × 3.19), which turned the radar into
  an oval, so x positions and widths are multiplied by 0.864.
- Bottom-aligned panels (health, ammo) were placed using a smaller height than they are
  drawn with, so their bottom was off-screen. They're declared 1.24× taller.
- Subtitles and messages use a console widget whose text keeps the font's pixel size.
  They now use `serpentinemedium-24`, the largest font the game ships.

Checked from in-game screenshots (`screenshot` command, which works even while the Mac is
locked): health/armour panel, radar, comm portrait and subtitles. Delete the pk3 to get
the original HUD back.

## Frame rate (choppy effects, e.g. the transporter beams in mission 1)

The game's FPS counter (`set fps 1`) showed only about 45 fps at 2880×1864, and the same
at 1440×932, so the GPU isn't the limit. A sampling profiler built into the timer shim
(sampling the main thread's EIP once per millisecond) put about 60% of the time in
`EF2.exe`'s renderer: per-vertex colour code (`ComputeColors`), TIKI model skinning and
sprite deforms. All of it is x87 floating-point code, which Rosetta 2 emulates slowly.
Another 16% went to `opengl32` thunks (one per GL call).

No setting removes the x87 cost. `r_primitives 2` (fewer, larger GL draw calls) gave
44 → 51 fps. It isn't saved in the config, so it goes in `base/global/autoexec.cfg`,
which the game runs at startup:

```
set r_primitives 2
```

Other cvars (`r_vertexLight`, `r_detailtextures`, `cg_drawviewmodel`, sound off) made no
difference.

> While testing, note that `wait` in this engine counts milliseconds, not frames (the
> command buffer runs inside the frame-limiter loop). Use the `fps` overlay to measure.

## Notes

- The game hides its window when it loses focus. Cmd+Tab back to it.
- The menu cursor moves by relative mouse motion, so it doesn't follow the macOS
  pointer exactly. This is normal for the engine.
