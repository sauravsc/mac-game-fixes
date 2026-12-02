# Dark Souls III (Steam 374320, CrossOver)

**Result:** sharp fullscreen on a 13" MacBook Air (M4, macOS 26, CrossOver 26.3) at about
53 fps on Medium, rendered at 1800×1165 and scaled smoothly to the 2880×1864 screen. HUD and
menus are a good size, and mouse, keyboard and text entry work. The picture is 16:9 with bars
above and below; the game has no 16:10 mode.

Setup: the "Steam Retina" bottle (`RetinaMode=y`), D3DMetal with
[tools/d3dmetal-retina](../../tools/d3dmetal-retina/), and a launcher from
[tools/crossover-launcher](../../tools/crossover-launcher/).

## Problems found

### 1. Wrong resolution and display mode switch

At first start the game picked 1710×1068 (a scaled Mac mode, not native), and Wine switched
the Mac's display mode to it. Choosing 2880×1864 in the game's menu switches back, but the
"Keep current settings?" prompt then ignores input and the setting reverts. Set it in
`%APPDATA%\DarkSoulsIII\GraphicsConfig.xml` (UTF-16) with the game closed:

```xml
<Resolution-FullScreenWidth>2880</Resolution-FullScreenWidth>
<Resolution-FullScreenHeight>1864</Resolution-FullScreenHeight>
```

### 2. Can't type a character name

The name field stayed empty: Alt was stuck in Wine after a Cmd+Tab. See
[tools/release-keys](../../tools/release-keys/). Tap Command once in the game, or use a
launcher built with `RELEASE_KEYS=1`.

### 3. Low frame rate

Measured with the DXVK HUD (`dxvk.hud = fps`) and the Metal HUD (`MTL_HUD_ENABLED=1`) at the
first bonfire area:

| Backend (`CX_GRAPHICS_BACKEND`) | Renders at | Settings | fps |
|---|---|---|---|
| DXVK (CrossOver's default) | 2880×1620 | High or Medium | ~25 |
| DXMT | 2880×1620 | High | ~22 |
| D3DMetal, stock | 1440×932 (soft, jagged text) | High / Medium | ~47 / 60 |
| D3DMetal + d3dmetal-retina, scale 2 | 2880×1864 | Medium / Low | ~30 / 32 |
| D3DMetal + d3dmetal-retina, scale 1.5 | 2160×1398 | Medium / Low | ~44 / 49 |
| **D3DMetal + d3dmetal-retina, scale 1.25** | **1800×1165** | **Medium** | **~53** |

At full resolution the M4's GPU is the limit (frame time = GPU time), and the graphics
presets matter much less than resolution: turning off SSAO, depth of field and motion blur
changed nothing. Stock D3DMetal only looks fast because it quietly renders at the point size
(the [d3dmetal-retina](../../tools/d3dmetal-retina/) page explains why).

## Launcher

The game must be started directly (not through `steam.exe -applaunch`) so it gets the
D3DMetal environment; `START_STEAM=1` starts Steam first if needed.

```sh
L="$HOME/Library/Application Support/CrossOver/Bottles/Steam Retina/d3dmetal-retina/libd3dmetalretina.dylib"
RELEASE_KEYS=1 START_STEAM=1 WAIT_FOR=DarkSoulsIII.exe GAME_ENV="SteamAppId=374320
SteamGameId=374320
CX_GRAPHICS_BACKEND=d3dmetal
D3DMETALRETINA_SCALE=1.25
CX_ENV=CX_APPLEGPTK_LIBD3DSHARED_PATH='$L'" \
tools/crossover-launcher/make_app.sh "$HOME/Applications/CrossOver/Retina Games/Dark Souls III.app" \
  "Dark Souls III" "Steam Retina" \
  'C:\Program Files (x86)\Steam\steamapps\common\DARK SOULS III\Game' DarkSoulsIII.exe
```

Use `D3DMETALRETINA_SCALE=1.5` for a sharper picture at about 44 fps.

## Notes

- Menus need the keyboard or mouse: E confirms, arrows move, Escape skips cinematics. The
  online agreement on first start has to be scrolled to the end (hold Down) before Accept works.
- "Unable to connect to the network" and offline mode: check Steam's
  `logs/connection_log.txt`. Here it said `Session Replaced`: the account had signed in on
  another device, which logs this Steam client off.
