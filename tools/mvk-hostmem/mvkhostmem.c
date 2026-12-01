/*
 * mvk-hostmem: a MoltenVK wrapper for 32-bit Vulkan games in CrossOver.
 *
 * A 32-bit game can only use pointers below 4 GB, so for every host-visible
 * allocation CrossOver allocates memory there itself and imports it into MoltenVK
 * with VK_EXT_external_memory_host (MoltenVK has no VK_EXT_map_memory_placed).
 * On macOS 26 the GPU can't use that imported memory: every command buffer fails
 * with "Insufficient Memory" (kIOGPUCommandBufferCallbackErrorOutOfMemory) and the
 * game shows a grey screen (The Sims Legacy Collection).
 *
 * This wrapper turns the import around: it allocates ordinary MoltenVK memory,
 * maps it, and remaps those pages (mach_vm_remap) over the address CrossOver
 * allocated. The game writes through its low address, the GPU reads memory that
 * MoltenVK allocated itself, and both see the same physical pages.
 *
 * Use: CX_LIBVULKAN=/path/libmvkhostmem.dylib (CrossOver loads it instead of
 * libMoltenVK.dylib). MVKHOSTMEM_REAL overrides the path of the real MoltenVK,
 * MVKHOSTMEM_LOG=/path/file logs each allocation.
 */
#include <dlfcn.h>
#include <stdarg.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <pthread.h>
#include <mach/mach.h>
#include <mach/mach_vm.h>

typedef void (*PFN)(void);
typedef PFN (*gpa_fn)(void *, const char *);
typedef int VkResult;
typedef struct VkBase { int sType; struct VkBase *pNext; } VkBase;
typedef struct { int sType; const void *pNext; uint64_t allocationSize; uint32_t memoryTypeIndex; } VkMemoryAllocateInfo;
typedef struct { int sType; const void *pNext; int handleType; void *pHostPointer; } VkImportMemoryHostPointerInfoEXT;
typedef struct { int sType; const void *pNext; uint32_t flags; uint64_t memory, offset, size; } VkMemoryMapInfoKHR;
typedef struct { int sType; const void *pNext; uint32_t flags; uint64_t memory; } VkMemoryUnmapInfoKHR;
#define STYPE_IMPORT_HOST_POINTER 1000178000
#define STYPE_MEMORY_MAP_PLACED_INFO 1000272002

static void *real;
static gpa_fn r_gipa, r_gdpa;
static FILE *lg;
static void L(const char *f, ...) { va_list a; if (!lg) return; va_start(a, f); vfprintf(lg, f, a); va_end(a); fflush(lg); }

struct mem { uint64_t handle; void *dev; char *host; uint64_t size; struct mem *next; };
static struct mem *mems;
static pthread_mutex_t lock = PTHREAD_MUTEX_INITIALIZER;
static struct mem *find(uint64_t h) { struct mem *m; for (m = mems; m; m = m->next) if (m->handle == h) return m; return NULL; }

static VkResult (*r_alloc)(void *, const VkMemoryAllocateInfo *, const void *, uint64_t *);
static void (*r_free)(void *, uint64_t, const void *);
static VkResult (*r_map)(void *, uint64_t, uint64_t, uint64_t, uint32_t, void **);
static void (*r_unmap)(void *, uint64_t);
static VkResult (*r_map2)(void *, const VkMemoryMapInfoKHR *, void **);
static VkResult (*r_unmap2)(void *, const VkMemoryUnmapInfoKHR *);

static VkResult w_alloc(void *dev, const VkMemoryAllocateInfo *info, const void *cb, uint64_t *out)
{
    VkBase *prev = (VkBase *)info, *p;
    VkImportMemoryHostPointerInfoEXT *imp = NULL;
    VkMemoryAllocateInfo copy;
    void *src = NULL;
    VkResult r;
    mach_vm_address_t dst;
    vm_prot_t cur, max;
    kern_return_t kr;
    uint64_t size;

    for (p = (VkBase *)info->pNext; p; prev = p, p = p->pNext)
        if (p->sType == STYPE_IMPORT_HOST_POINTER) { imp = (VkImportMemoryHostPointerInfoEXT *)p; break; }
    if (!imp || !r_map) return r_alloc(dev, info, cb, out);

    /* Same allocation without the import struct. */
    copy = *info;
    if (prev == (VkBase *)info) copy.pNext = imp->pNext;
    else prev->pNext = (VkBase *)imp->pNext;
    r = r_alloc(dev, &copy, cb, out);
    if (prev != (VkBase *)info) prev->pNext = (VkBase *)imp;
    if (r) { L("alloc %llu type %u failed %d, falling back to import\n", info->allocationSize, info->memoryTypeIndex, r); return r_alloc(dev, info, cb, out); }

    size = (info->allocationSize + vm_page_size - 1) & ~(uint64_t)(vm_page_size - 1);
    if ((r = r_map(dev, *out, 0, ~0ull, 0, &src)) || !src) { L("map failed %d\n", r); goto fallback; }
    dst = (mach_vm_address_t)imp->pHostPointer;
    kr = mach_vm_remap(mach_task_self(), &dst, size, 0, VM_FLAGS_FIXED | VM_FLAGS_OVERWRITE,
                       mach_task_self(), (mach_vm_address_t)src, FALSE, &cur, &max, VM_INHERIT_NONE);
    if (kr != KERN_SUCCESS || dst != (mach_vm_address_t)imp->pHostPointer) { L("remap %p <- %p size %llu failed %d\n", imp->pHostPointer, src, size, kr); r_unmap(dev, *out); goto fallback; }

    struct mem *m = calloc(1, sizeof *m);
    m->handle = *out; m->dev = dev; m->host = imp->pHostPointer; m->size = info->allocationSize;
    pthread_mutex_lock(&lock); m->next = mems; mems = m; pthread_mutex_unlock(&lock);
    L("alloc %llu type %u: %p now shares MoltenVK memory %p\n", info->allocationSize, info->memoryTypeIndex, imp->pHostPointer, src);
    return 0;

fallback:
    r_free(dev, *out, cb);
    return r_alloc(dev, info, cb, out);
}

static void w_free(void *dev, uint64_t h, const void *cb)
{
    struct mem **pp, *m = NULL;
    pthread_mutex_lock(&lock);
    for (pp = &mems; *pp; pp = &(*pp)->next) if ((*pp)->handle == h) { m = *pp; *pp = m->next; break; }
    pthread_mutex_unlock(&lock);
    if (m) { r_unmap(dev, h); free(m); }
    r_free(dev, h, cb);
}

/* Imported memory maps to the host pointer; ours is already mapped there. */
static VkResult w_map(void *dev, uint64_t h, uint64_t off, uint64_t size, uint32_t flags, void **data)
{
    struct mem *m; pthread_mutex_lock(&lock); m = find(h); pthread_mutex_unlock(&lock);
    if (m) { *data = m->host + off; return 0; }
    return r_map(dev, h, off, size, flags, data);
}
static void w_unmap(void *dev, uint64_t h)
{
    struct mem *m; pthread_mutex_lock(&lock); m = find(h); pthread_mutex_unlock(&lock);
    if (!m) r_unmap(dev, h);
}
static VkResult w_map2(void *dev, const VkMemoryMapInfoKHR *info, void **data)
{
    struct mem *m; pthread_mutex_lock(&lock); m = find(info->memory); pthread_mutex_unlock(&lock);
    if (m) { *data = m->host + info->offset; return 0; }
    return r_map2(dev, info, data);
}
static VkResult w_unmap2(void *dev, const VkMemoryUnmapInfoKHR *info)
{
    struct mem *m; pthread_mutex_lock(&lock); m = find(info->memory); pthread_mutex_unlock(&lock);
    return m ? 0 : r_unmap2(dev, info);
}

static PFN wrap(const char *n, PFN f)
{
    if (!f) return f;
#define W(name, rv, wv) if (!strcmp(n, name)) { *(PFN *)&rv = f; return (PFN)wv; }
    W("vkAllocateMemory", r_alloc, w_alloc)
    W("vkFreeMemory", r_free, w_free)
    W("vkMapMemory", r_map, w_map)
    W("vkUnmapMemory", r_unmap, w_unmap)
    W("vkMapMemory2KHR", r_map2, w_map2)
    W("vkMapMemory2", r_map2, w_map2)
    W("vkUnmapMemory2KHR", r_unmap2, w_unmap2)
    W("vkUnmapMemory2", r_unmap2, w_unmap2)
    return f;
}

static void init(void)
{
    char path[1024]; const char *e;
    if (real) return;
    if ((e = getenv("MVKHOSTMEM_LOG"))) lg = fopen(e, "a");
    if ((e = getenv("MVKHOSTMEM_REAL"))) snprintf(path, sizeof path, "%s", e);
    else snprintf(path, sizeof path, "%s/Applications/CrossOver.app/Contents/SharedSupport/CrossOver/lib64/libMoltenVK.dylib", getenv("HOME"));
    real = dlopen(path, RTLD_NOW | RTLD_LOCAL);
    if (!real) real = dlopen("/Applications/CrossOver.app/Contents/SharedSupport/CrossOver/lib64/libMoltenVK.dylib", RTLD_NOW | RTLD_LOCAL);
    if (!real) { L("can't load MoltenVK: %s\n", dlerror()); abort(); }
    r_gipa = (gpa_fn)dlsym(real, "vkGetInstanceProcAddr");
    r_gdpa = (gpa_fn)dlsym(real, "vkGetDeviceProcAddr");
    L("mvk-hostmem: loaded %s\n", path);
}

PFN vkGetDeviceProcAddr(void *dev, const char *n);
PFN vkGetInstanceProcAddr(void *inst, const char *n)
{
    init();
    if (!strcmp(n, "vkGetInstanceProcAddr")) return (PFN)vkGetInstanceProcAddr;
    if (!strcmp(n, "vkGetDeviceProcAddr")) return (PFN)vkGetDeviceProcAddr;
    return wrap(n, r_gipa(inst, n));
}
PFN vkGetDeviceProcAddr(void *dev, const char *n)
{
    init();
    if (!strcmp(n, "vkGetDeviceProcAddr")) return (PFN)vkGetDeviceProcAddr;
    return wrap(n, r_gdpa(dev, n));
}
/* Global entry points some loaders look up with dlsym. */
#define FWD(name, params, args) VkResult name params { init(); return ((VkResult (*) params)r_gipa(NULL, #name)) args; }
FWD(vkCreateInstance, (const void *ci, const void *cb, void **inst), (ci, cb, inst))
FWD(vkEnumerateInstanceExtensionProperties, (const char *l, uint32_t *n, void *p), (l, n, p))
FWD(vkEnumerateInstanceLayerProperties, (uint32_t *n, void *p), (n, p))
FWD(vkEnumerateInstanceVersion, (uint32_t *v), (v))
