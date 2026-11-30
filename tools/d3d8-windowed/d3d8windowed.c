// d3d8.dll proxy: turns fullscreen Direct3D 8 devices into windowed ones that fill the
// (Wine virtual) desktop. Wine minimizes a fullscreen d3d8 game and marks its device
// lost whenever it loses focus; some games (Star Trek: Armada II) don't rebuild their 3D
// scene after the Reset, so the view stays grey. A windowed device is never lost.
// The desktop is switched to the requested size first, so it still looks fullscreen.
#include <windows.h>
#include <d3d8.h>

typedef HRESULT (WINAPI *create_device_fn)(IDirect3D8 *, UINT, D3DDEVTYPE, HWND, DWORD,
                                           D3DPRESENT_PARAMETERS *, IDirect3DDevice8 **);
typedef HRESULT (WINAPI *reset_fn)(IDirect3DDevice8 *, D3DPRESENT_PARAMETERS *);
static create_device_fn real_create_device;
static reset_fn real_reset;
static HWND device_window;

static void patch(void **vtbl, int i, void *fn, void **orig)
{
    DWORD old;
    if (vtbl[i] == fn) return;
    if (!*orig) *orig = vtbl[i];
    VirtualProtect(&vtbl[i], sizeof(void *), PAGE_READWRITE, &old);
    vtbl[i] = fn;
    VirtualProtect(&vtbl[i], sizeof(void *), old, &old);
}

static void make_windowed(D3DPRESENT_PARAMETERS *pp, HWND focus)
{
    DEVMODEW dm = { .dmSize = sizeof(dm) };
    HWND win;
    if (!pp || pp->Windowed) return;
    win = pp->hDeviceWindow ? pp->hDeviceWindow : focus;
    if (win) device_window = win;
    dm.dmFields = DM_PELSWIDTH | DM_PELSHEIGHT;
    dm.dmPelsWidth = pp->BackBufferWidth;
    dm.dmPelsHeight = pp->BackBufferHeight;
    ChangeDisplaySettingsExW(NULL, &dm, NULL, CDS_FULLSCREEN, NULL);
    if (device_window)
        SetWindowPos(device_window, HWND_TOP, 0, 0, pp->BackBufferWidth, pp->BackBufferHeight,
                     SWP_NOACTIVATE | SWP_NOOWNERZORDER);
    pp->Windowed = TRUE;
    pp->FullScreen_RefreshRateInHz = 0;
    pp->FullScreen_PresentationInterval = 0;
}

static HRESULT WINAPI my_reset(IDirect3DDevice8 *dev, D3DPRESENT_PARAMETERS *pp)
{
    make_windowed(pp, device_window);
    return real_reset(dev, pp);
}

static HRESULT WINAPI my_create_device(IDirect3D8 *d3d, UINT adapter, D3DDEVTYPE type, HWND focus,
                                       DWORD flags, D3DPRESENT_PARAMETERS *pp, IDirect3DDevice8 **out)
{
    HRESULT hr;
    make_windowed(pp, focus);
    hr = real_create_device(d3d, adapter, type, focus, flags, pp, out);
    if (SUCCEEDED(hr) && out && *out) patch(*(void ***)*out, 14, my_reset, (void **)&real_reset);
    return hr;
}

static HMODULE real_dll(void)
{
    static HMODULE h;
    char path[MAX_PATH];
    if (!h)
    {
        GetSystemDirectoryA(path, MAX_PATH);
        lstrcatA(path, "\\d3d8.dll");
        h = LoadLibraryA(path);
    }
    return h;
}

IDirect3D8 * WINAPI Direct3DCreate8(UINT sdk)
{
    IDirect3D8 *(WINAPI *create)(UINT) = (void *)GetProcAddress(real_dll(), "Direct3DCreate8");
    IDirect3D8 *d3d = create ? create(sdk) : NULL;
    if (d3d) patch(*(void ***)d3d, 15, my_create_device, (void **)&real_create_device);
    return d3d;
}

#define FWD(name, ret, args, call) \
    ret WINAPI name args { ret (WINAPI *f) args = (void *)GetProcAddress(real_dll(), #name); return f call; }
FWD(ValidatePixelShader, HRESULT, (DWORD *a, DWORD *b, BOOL c, char **d), (a, b, c, d))
FWD(ValidateVertexShader, HRESULT, (DWORD *a, DWORD *b, DWORD *c, BOOL d, char **e), (a, b, c, d, e))
void WINAPI DebugSetMute(void) { void (WINAPI *f)(void) = (void *)GetProcAddress(real_dll(), "DebugSetMute"); if (f) f(); }
