# mvk-hostmem

A MoltenVK wrapper that fixes 32-bit Vulkan games in CrossOver on macOS 26 (Tahoe).
The symptom is a grey or frozen screen, with MoltenVK reporting this on every frame:

```
[mvk-error] VK_ERROR_OUT_OF_DEVICE_MEMORY: MTLCommandBuffer "vkQueueSubmit MTLCommandBuffer
on Queue 0-0" execution failed (code 8): Insufficient Memory
(00000008:kIOGPUCommandBufferCallbackErrorOutOfMemory)
```

Found with [The Sims Legacy Collection](../../games/the-sims-legacy-collection/).

## Cause

A 32-bit game can only use pointers below 4 GB. When it allocates CPU-visible GPU memory,
Wine can't hand it MoltenVK's own mapping, because that sits above 4 GB. Wine prefers
`VK_EXT_map_memory_placed` to map the memory at a low address, but MoltenVK (1.2.10 in
CrossOver 26.3, and 1.4.2) doesn't implement it. So CrossOver allocates the memory below
4 GB itself and imports it with `VK_EXT_external_memory_host` (the log shows
`fixme:vulkan:allocate_external_host_memory Using VK_EXT_external_memory_host`). The GPU
fails on any command buffer that uses that imported memory.

On Apple Silicon every MoltenVK memory type is device-local, and the CPU-visible one
(type 1, flags `0xf`) is what games use for vertex, uniform and staging buffers. The Sims
allocates four blocks there (32 to 128 MB). Its images were already in GPU-only memory,
so changing which memory type images use doesn't help.

## Fix

The wrapper sits between Wine and MoltenVK. When Wine imports a host pointer:

1. it allocates the same size and memory type normally, without the import;
2. maps it (MoltenVK memory, above 4 GB);
3. remaps those pages over Wine's low address with `mach_vm_remap(..., copy=FALSE)`,
   so both addresses share the same physical pages;
4. answers `vkMapMemory` for that memory with the low address.

The game writes through its low address, and the GPU reads memory MoltenVK allocated
itself. Allocations without a host pointer, and every 64-bit app, pass straight through.
If a step fails, the wrapper falls back to the original import.

## Build and install

```sh
tools/mvk-hostmem/build.sh        # x86_64: CrossOver's Wine runs under Rosetta 2
B="$HOME/Library/Application Support/CrossOver/Bottles/<bottle>"
mkdir -p "$B/mvk-hostmem" && cp tools/mvk-hostmem/libmvkhostmem.dylib "$B/mvk-hostmem/"
```

CrossOver's `win32u.so` loads the Vulkan driver named by `CX_LIBVULKAN` instead of its
`libMoltenVK.dylib`. Add it to the bottle's `cxbottle.conf`, in `[EnvironmentVariables]`:

```
"CX_LIBVULKAN" = "/Users/<you>/Library/Application Support/CrossOver/Bottles/<bottle>/mvk-hostmem/libmvkhostmem.dylib"
```

Restart Steam in that bottle (`steam.exe -shutdown`), because Steam starts the games and
they inherit its environment.

Optional environment variables:
- `MVKHOSTMEM_LOG=/path/file` logs each allocation it remaps.
- `MVKHOSTMEM_REAL=/path/libMoltenVK.dylib` loads a different MoltenVK. The default is
  `~/Applications/CrossOver.app/...`, falling back to `/Applications/CrossOver.app/...`.

To undo, remove the `CX_LIBVULKAN` line and restart Steam.
