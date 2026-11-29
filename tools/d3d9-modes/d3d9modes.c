/*
 * d3d9-modes: a tiny d3d9.dll proxy that adds the classic 4:3 display modes
 * (640x480 ... 1600x1200) to the adapter mode list.
 *
 * macOS only reports its own scaled modes (e.g. 1440x900, 1440x932), so old
 * games and GOG's dxcfg wrappers that insist on 4:3 modes fail with errors like
 * "No compatible Direct3D8 hardware accelerator detected". Wrappers such as
 * GOG's d3d8.dll render through d3d9 and scale the image themselves, so the
 * modes only need to be *listed*. Everything else is passed straight through.
 *
 * Install: copy d3d9.dll next to the game exe and set a d3d9=native,builtin
 * DLL override for that exe.
 */
#define COBJMACROS
#define INITGUID
#include <windows.h>
#include <d3d9.h>

static HMODULE real;
typedef IDirect3D9 *(WINAPI *create9_fn)(UINT);
typedef HRESULT (WINAPI *create9ex_fn)(UINT, IDirect3D9Ex **);

static const struct { UINT w, h; } extra[] = {
    {640,480},{800,600},{1024,768},{1152,864},{1280,960},{1280,1024},{1600,1200}
};

typedef struct {
    IDirect3D9 iface;
    LONG ref;
    IDirect3D9 *r;
} proxy;

#define P(x) ((proxy *)(x))

static void load_real(void)
{
    char path[MAX_PATH];
    if (real) return;
    GetSystemDirectoryA(path, sizeof(path));
    lstrcatA(path, "\\d3d9.dll");
    real = LoadLibraryA(path);
}

/* Build the merged mode list for (adapter, format): real modes + missing extras. */
static UINT merged(IDirect3D9 *r, UINT ad, D3DFORMAT f, D3DDISPLAYMODE *out, UINT max)
{
    UINT n = IDirect3D9_GetAdapterModeCount(r, ad, f), count = 0, i, j;
    for (i = 0; i < n; i++) {
        D3DDISPLAYMODE m;
        if (FAILED(IDirect3D9_EnumAdapterModes(r, ad, f, i, &m))) continue;
        if (out && count < max) out[count] = m;
        count++;
    }
    if (n == 0) return count;           /* format not supported at all: add nothing */
    for (j = 0; j < sizeof(extra) / sizeof(extra[0]); j++) {
        BOOL have = FALSE;
        for (i = 0; i < n; i++) {
            D3DDISPLAYMODE m;
            if (SUCCEEDED(IDirect3D9_EnumAdapterModes(r, ad, f, i, &m)) && m.Width == extra[j].w && m.Height == extra[j].h) { have = TRUE; break; }
        }
        if (have) continue;
        if (out && count < max) {
            out[count].Width = extra[j].w; out[count].Height = extra[j].h;
            out[count].RefreshRate = 60; out[count].Format = f;
        }
        count++;
    }
    return count;
}

static HRESULT WINAPI px_QueryInterface(IDirect3D9 *t, REFIID iid, void **o)
{
    if (IsEqualGUID(iid, &IID_IUnknown) || IsEqualGUID(iid, &IID_IDirect3D9)) { *o = t; IDirect3D9_AddRef(t); return S_OK; }
    return IDirect3D9_QueryInterface(P(t)->r, iid, o);
}
static ULONG WINAPI px_AddRef(IDirect3D9 *t) { return InterlockedIncrement(&P(t)->ref); }
static ULONG WINAPI px_Release(IDirect3D9 *t)
{
    ULONG r = InterlockedDecrement(&P(t)->ref);
    if (!r) { IDirect3D9_Release(P(t)->r); HeapFree(GetProcessHeap(), 0, t); }
    return r;
}
static HRESULT WINAPI px_RegisterSoftwareDevice(IDirect3D9 *t, void *f) { return IDirect3D9_RegisterSoftwareDevice(P(t)->r, f); }
static UINT WINAPI px_GetAdapterCount(IDirect3D9 *t) { return IDirect3D9_GetAdapterCount(P(t)->r); }
static HRESULT WINAPI px_GetAdapterIdentifier(IDirect3D9 *t, UINT a, DWORD f, D3DADAPTER_IDENTIFIER9 *i) { return IDirect3D9_GetAdapterIdentifier(P(t)->r, a, f, i); }
static UINT WINAPI px_GetAdapterModeCount(IDirect3D9 *t, UINT a, D3DFORMAT f) { return merged(P(t)->r, a, f, NULL, 0); }
static HRESULT WINAPI px_EnumAdapterModes(IDirect3D9 *t, UINT a, D3DFORMAT f, UINT idx, D3DDISPLAYMODE *m)
{
    D3DDISPLAYMODE list[512];
    UINT n = merged(P(t)->r, a, f, list, 512);
    if (!m) return D3DERR_INVALIDCALL;
    if (idx >= n || idx >= 512) return D3DERR_INVALIDCALL;
    *m = list[idx];
    return D3D_OK;
}
static HRESULT WINAPI px_GetAdapterDisplayMode(IDirect3D9 *t, UINT a, D3DDISPLAYMODE *m) { return IDirect3D9_GetAdapterDisplayMode(P(t)->r, a, m); }
static HRESULT WINAPI px_CheckDeviceType(IDirect3D9 *t, UINT a, D3DDEVTYPE d, D3DFORMAT df, D3DFORMAT bf, BOOL w) { return IDirect3D9_CheckDeviceType(P(t)->r, a, d, df, bf, w); }
static HRESULT WINAPI px_CheckDeviceFormat(IDirect3D9 *t, UINT a, D3DDEVTYPE d, D3DFORMAT af, DWORD u, D3DRESOURCETYPE r, D3DFORMAT cf) { return IDirect3D9_CheckDeviceFormat(P(t)->r, a, d, af, u, r, cf); }
static HRESULT WINAPI px_CheckDeviceMultiSampleType(IDirect3D9 *t, UINT a, D3DDEVTYPE d, D3DFORMAT f, BOOL w, D3DMULTISAMPLE_TYPE m, DWORD *q) { return IDirect3D9_CheckDeviceMultiSampleType(P(t)->r, a, d, f, w, m, q); }
static HRESULT WINAPI px_CheckDepthStencilMatch(IDirect3D9 *t, UINT a, D3DDEVTYPE d, D3DFORMAT af, D3DFORMAT rf, D3DFORMAT df) { return IDirect3D9_CheckDepthStencilMatch(P(t)->r, a, d, af, rf, df); }
static HRESULT WINAPI px_CheckDeviceFormatConversion(IDirect3D9 *t, UINT a, D3DDEVTYPE d, D3DFORMAT s, D3DFORMAT f) { return IDirect3D9_CheckDeviceFormatConversion(P(t)->r, a, d, s, f); }
static HRESULT WINAPI px_GetDeviceCaps(IDirect3D9 *t, UINT a, D3DDEVTYPE d, D3DCAPS9 *c) { return IDirect3D9_GetDeviceCaps(P(t)->r, a, d, c); }
static HMONITOR WINAPI px_GetAdapterMonitor(IDirect3D9 *t, UINT a) { return IDirect3D9_GetAdapterMonitor(P(t)->r, a); }
static HRESULT WINAPI px_CreateDevice(IDirect3D9 *t, UINT a, D3DDEVTYPE d, HWND w, DWORD f, D3DPRESENT_PARAMETERS *pp, IDirect3DDevice9 **dev)
{
    HRESULT hr = IDirect3D9_CreateDevice(P(t)->r, a, d, w, f, pp, dev);
    if (FAILED(hr) && pp && !pp->Windowed) {
        /* An emulated mode in exclusive fullscreen: use a desktop-sized back buffer instead. */
        D3DDISPLAYMODE m; D3DPRESENT_PARAMETERS p2 = *pp;
        if (SUCCEEDED(IDirect3D9_GetAdapterDisplayMode(P(t)->r, a, &m))) {
            p2.BackBufferWidth = m.Width; p2.BackBufferHeight = m.Height; p2.FullScreen_RefreshRateInHz = m.RefreshRate;
            hr = IDirect3D9_CreateDevice(P(t)->r, a, d, w, f, &p2, dev);
        }
    }
    return hr;
}

static IDirect3D9Vtbl vtbl = {
    px_QueryInterface, px_AddRef, px_Release, px_RegisterSoftwareDevice, px_GetAdapterCount, px_GetAdapterIdentifier,
    px_GetAdapterModeCount, px_EnumAdapterModes, px_GetAdapterDisplayMode, px_CheckDeviceType, px_CheckDeviceFormat,
    px_CheckDeviceMultiSampleType, px_CheckDepthStencilMatch, px_CheckDeviceFormatConversion, px_GetDeviceCaps,
    px_GetAdapterMonitor, px_CreateDevice
};

__declspec(dllexport) IDirect3D9 *WINAPI Direct3DCreate9(UINT sdk)
{
    IDirect3D9 *r;
    proxy *p;
    load_real();
    if (!real) return NULL;
    r = ((create9_fn)GetProcAddress(real, "Direct3DCreate9"))(sdk);
    if (!r) return NULL;
    p = HeapAlloc(GetProcessHeap(), HEAP_ZERO_MEMORY, sizeof(*p));
    p->iface.lpVtbl = &vtbl; p->ref = 1; p->r = r;
    return &p->iface;
}

/* Pass-throughs for the rest of d3d9's exports that wrappers commonly import. */
__declspec(dllexport) HRESULT WINAPI Direct3DCreate9Ex(UINT sdk, IDirect3D9Ex **out)
{ load_real(); return ((create9ex_fn)GetProcAddress(real, "Direct3DCreate9Ex"))(sdk, out); }
__declspec(dllexport) int WINAPI D3DPERF_BeginEvent(DWORD c, LPCWSTR n)
{ load_real(); return ((int (WINAPI *)(DWORD, LPCWSTR))GetProcAddress(real, "D3DPERF_BeginEvent"))(c, n); }
__declspec(dllexport) int WINAPI D3DPERF_EndEvent(void)
{ load_real(); return ((int (WINAPI *)(void))GetProcAddress(real, "D3DPERF_EndEvent"))(); }
__declspec(dllexport) void WINAPI D3DPERF_SetMarker(DWORD c, LPCWSTR n)
{ load_real(); ((void (WINAPI *)(DWORD, LPCWSTR))GetProcAddress(real, "D3DPERF_SetMarker"))(c, n); }
__declspec(dllexport) void WINAPI D3DPERF_SetRegion(DWORD c, LPCWSTR n)
{ load_real(); ((void (WINAPI *)(DWORD, LPCWSTR))GetProcAddress(real, "D3DPERF_SetRegion"))(c, n); }
__declspec(dllexport) BOOL WINAPI D3DPERF_QueryRepeatFrame(void)
{ load_real(); return ((BOOL (WINAPI *)(void))GetProcAddress(real, "D3DPERF_QueryRepeatFrame"))(); }
__declspec(dllexport) void WINAPI D3DPERF_SetOptions(DWORD o)
{ load_real(); ((void (WINAPI *)(DWORD))GetProcAddress(real, "D3DPERF_SetOptions"))(o); }
__declspec(dllexport) DWORD WINAPI D3DPERF_GetStatus(void)
{ load_real(); return ((DWORD (WINAPI *)(void))GetProcAddress(real, "D3DPERF_GetStatus"))(); }
