# d3dmetal-retina

Lets CrossOver's **D3DMetal** backend (Apple's Game Porting Toolkit, for Direct3D 11/12 games)
render above the screen's point size in a Retina bottle (`RetinaMode=y`). Found with
[Dark Souls III](../../games/dark-souls-3/).

## Problem

In a Retina bottle the game is told the screen is 2880×1864 (13" MacBook Air), but with
D3DMetal the picture is soft and text has jagged, stair-stepped edges. The Metal HUD
(`MTL_HUD_ENABLED=1`) shows why: the drawable is 1440×932.

CrossOver's `libd3dshared.dylib` connects D3DMetal to Wine's Mac driver. It sizes D3DMetal's
swapchain (`ResizeBacking`) and its `CAMetalLayer` from AppKit sizes (`-[NSView frame]`,
`-[NSScreen frame]`), which are in points. So D3DMetal resizes the game's swapchain to the
point size, the game renders at 1440×932, and macOS scales it up.

DXVK and DXMT don't have this problem, but in Dark Souls III they were much slower (about
25 and 22 fps at full resolution, against about 53 here at 1.25×).

## Fix

`libd3dmetalretina.dylib` wraps `libd3dshared.dylib` (it re-exports the real library). For
calls that come from `libd3dshared` or D3DMetal only, it:

- multiplies `-[NSView frame]` and `-[NSScreen frame]` by a scale, so the swapchain is created
  and resized at that size;
- multiplies point sizes passed to `-[CAMetalLayer setDrawableSize:]` and sets the layer's
  `contentsScale` to match, so macOS shows the drawable without an extra resize.

The scale is the screen's backing scale (2) unless `D3DMETALRETINA_SCALE` is set. A value
between 1 and 2 renders at that fraction of the pixel size and lets macOS scale it smoothly
to the screen, which is the speed setting: 1.5 renders at 2160×1398, 1.25 at 1800×1165.

## Build and use

```sh
tools/d3dmetal-retina/build.sh     # x86_64; links against CrossOver's libd3dshared.dylib
B="$HOME/Library/Application Support/CrossOver/Bottles/<bottle>"
mkdir -p "$B/d3dmetal-retina" && cp tools/d3dmetal-retina/libd3dmetalretina.dylib "$B/d3dmetal-retina/"
```

CrossOver's `ntdll` loads the library named by `CX_APPLEGPTK_LIBD3DSHARED_PATH`. CrossOver's
`wine` script sets that variable itself *after* applying the bottle's environment, so neither
`cxbottle.conf` nor the plain environment can change it. The script applies `CX_ENV` (or its
`--env` option) last, so pass it through that, together with the D3DMetal backend:

```sh
CX_GRAPHICS_BACKEND=d3dmetal D3DMETALRETINA_SCALE=1.25 \
CX_ENV="CX_APPLEGPTK_LIBD3DSHARED_PATH='$B/d3dmetal-retina/libd3dmetalretina.dylib'" \
  ~/Applications/CrossOver.app/Contents/SharedSupport/CrossOver/bin/wine --bottle <bottle> game.exe
```

A game started by Steam inherits Steam's environment instead, so start the game exe directly
(with `SteamAppId=<id>`), for example with a launcher from
[tools/crossover-launcher](../crossover-launcher/) built with `START_STEAM=1`.

`D3DMETALRETINA_LOG=<file>` logs each size change it makes. Tested with CrossOver 26.3
(Game Porting Toolkit 3.0) on macOS 26.
