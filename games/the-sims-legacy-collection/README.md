# The Sims Legacy Collection (Steam 3314060, CrossOver)

**Symptom:** The game starts full screen but stays solid grey. Escape and clicks do
nothing. The process keeps running at about 30% CPU.

**Result after fix:** Neighbourhood and lots render sharp at 2880×1864 (13" MacBook Air,
Retina bottle). The HUD is a usable size, and the pointer, clicks and edge scrolling work.
Tested on macOS 26 with CrossOver 26.3.

## Cause: 32-bit Vulkan memory on macOS 26

The Legacy Collection renders with Vulkan (it loads `vulkan-1.dll`, not DirectDraw), and
`Sims.exe` is 32-bit. With `MVK_CONFIG_LOG_LEVEL=2`, MoltenVK showed a correct swapchain
(`2880x1864`, contents scale 2.0), then this error for every command buffer:

```
VK_ERROR_OUT_OF_DEVICE_MEMORY: ... (00000008:kIOGPUCommandBufferCallbackErrorOutOfMemory)
```

The game only makes 7 allocations, so it isn't really out of memory. The errors are the
same with Retina mode off and with MoltenVK 1.4.2. CrossOver backs the 32-bit game's
CPU-visible memory with host memory it imports into MoltenVK, and the GPU can't use that
memory. [tools/mvk-hostmem](../../tools/mvk-hostmem/) explains the details and the fix.
A CodeWeavers forum post also lists the grey screen as a known problem on macOS Tahoe.

## Fix

1. Build and install [tools/mvk-hostmem](../../tools/mvk-hostmem/) in the bottle (set
   `CX_LIBVULKAN` in `cxbottle.conf`), then restart Steam.
2. In game, Options → Graphics → Resolution: pick your screen's native resolution
   (`2880x1864 (14:9)` here). It applies the next time the game starts. The default
   1024×768 is a soft, upscaled 4:3 picture.

## Notes

- `-w` (windowed) fails with "Color must be set to 16 bit (high color)", so use full screen.
- The neighbourhood picture is fixed-size, so the `-r<width>x<height>` launch option
  didn't change it. The in-game setting changes the lot view.
- One stock family (the Charming family, 69 First Avenue) shows a noisy portrait in its
  neighbourhood tooltip. Other families' portraits are fine, so this may be the game's own
  data.
