// d3d8.dll proxy: turns fullscreen Direct3D 8 devices into windowed ones that fill the
// (Wine virtual) desktop. Wine minimizes a fullscreen d3d8 game and marks its device
// lost whenever it loses focus; some games (Star Trek: Armada II) don't rebuild their 3D
// scene after the Reset, so the view stays grey. A windowed device is never lost.
// The desktop is switched to the requested size first, so it still looks fullscreen.
//
// With HKCU\Software\Wine\AppDefaults\<exe>\GameShim\KeepDesktop = "y" the desktop keeps
// its size instead: the window always fills it, Direct3D stretches smaller resolutions
// (e.g. 800x600 menus) to fit, and the game's mouse coordinates are scaled to match.
// That keeps a Retina virtual desktop (e.g. 2048x1536 = 1024x768 points) the same size
// on screen whatever resolution the game uses.
#include <windows.h>
#include <d3d8.h>
#include <stdio.h>
#define GET_X_LPARAM_(l) ((int)(short)LOWORD(l))
#define GET_Y_LPARAM_(l) ((int)(short)HIWORD(l))

typedef HRESULT (WINAPI *create_device_fn)(IDirect3D8 *, UINT, D3DDEVTYPE, HWND, DWORD,
                                           D3DPRESENT_PARAMETERS *, IDirect3DDevice8 **);
typedef HRESULT (WINAPI *reset_fn)(IDirect3DDevice8 *, D3DPRESENT_PARAMETERS *);
static create_device_fn real_create_device;
static reset_fn real_reset;
typedef HRESULT (WINAPI *present_fn)(IDirect3DDevice8 *, const RECT *, const RECT *, HWND, const RGNDATA *);
static present_fn real_present;
static HWND device_window;
static BOOL keep_desktop;
static BOOL adopt_all_later;
static double sx = 1, sy = 1;      /* window pixels per game pixel */
static UINT bb_w, bb_h;
static WNDPROC game_proc;
static WNDPROC game_proc_extra[32];

static HWND extra[32];             /* the game's other windows laid over its main one (menus) */
static int n_extra;
static BOOL is_extra(HWND h) { for (int i = 0; i < n_extra; i++) if (extra[i] == h) return TRUE; return FALSE; }
static BOOL scaling(HWND h) { return keep_desktop && h && (h == device_window || is_extra(h)) && (sx != 1 || sy != 1); }
static int win_w, win_h;           /* GameShim\\WindowSize, default: the screen */
static void desk_size(int *w, int *h) { *w = win_w ? win_w : GetSystemMetrics(SM_CXSCREEN); *h = win_h ? win_h : GetSystemMetrics(SM_CYSCREEN); }

static POINT origin(void) { POINT o = {0, 0}; if (device_window) ClientToScreen(device_window, &o); return o; }
static POINT origin_of(HWND h) { POINT o = {0, 0}; ClientToScreen(h, &o); return o; }
static BOOL WINAPI my_GetCursorPos(POINT *p)
{
    if (!GetCursorPos(p)) return FALSE;
    if (scaling(device_window)) { POINT o = origin(); p->x = o.x + (LONG)((p->x - o.x) / sx); p->y = o.y + (LONG)((p->y - o.y) / sy); }
    return TRUE;
}
static BOOL WINAPI my_SetCursorPos(int x, int y)
{
    if (scaling(device_window)) { POINT o = origin(); x = o.x + (int)((x - o.x) * sx + 0.5); y = o.y + (int)((y - o.y) * sy + 0.5); }
    return SetCursorPos(x, y);
}
static BOOL WINAPI my_GetClientRect(HWND h, RECT *r)
{
    if (!GetClientRect(h, r)) return FALSE;
    if (scaling(h) && h == device_window) { r->right = bb_w; r->bottom = bb_h; }
    else if (scaling(h)) { r->right = (LONG)(r->right / sx + 0.5); r->bottom = (LONG)(r->bottom / sy + 0.5); }
    return TRUE;
}
static BOOL WINAPI my_ScreenToClient(HWND h, POINT *p)
{
    if (!ScreenToClient(h, p)) return FALSE;
    if (scaling(h)) { p->x = (LONG)(p->x / sx); p->y = (LONG)(p->y / sy); }
    return TRUE;
}
static BOOL WINAPI my_ClientToScreen(HWND h, POINT *p)
{
    if (scaling(h)) { p->x = (LONG)(p->x * sx + 0.5); p->y = (LONG)(p->y * sy + 0.5); }
    return ClientToScreen(h, p);
}
static void fill_desktop(HWND h)
{
    int w, ht, x, y; desk_size(&w, &ht);
    x = (GetSystemMetrics(SM_CXSCREEN) - w) / 2; y = (GetSystemMetrics(SM_CYSCREEN) - ht) / 2;
    SetWindowPos(h, HWND_TOP, x > 0 ? x : 0, y > 0 ? y : 0, w, ht, SWP_NOACTIVATE | SWP_NOOWNERZORDER);
}
static BOOL WINAPI my_SetWindowPos(HWND h, HWND after, int x, int y, int w, int ht, UINT f)
{
    if (keep_desktop && h == device_window) { fill_desktop(h); f |= SWP_NOSIZE | SWP_NOMOVE; }
    else if (scaling(h)) { POINT o = origin(); if (!(GetWindowLongA(h, GWL_STYLE) & WS_CHILD)) { x = o.x + (int)((x - o.x) * sx); y = o.y + (int)((y - o.y) * sy); } else { x = (int)(x * sx); y = (int)(y * sy); } w = (int)(w * sx + 0.5); ht = (int)(ht * sy + 0.5); }
    return SetWindowPos(h, after, x, y, w, ht, f);
}
static BOOL WINAPI my_MoveWindow(HWND h, int x, int y, int w, int ht, BOOL repaint)
{
    if (keep_desktop && h == device_window) { fill_desktop(h); return TRUE; }
    if (scaling(h)) return my_SetWindowPos(h, NULL, x, y, w, ht, SWP_NOZORDER | SWP_NOACTIVATE | (repaint ? 0 : SWP_NOREDRAW));
    return MoveWindow(h, x, y, w, ht, repaint);
}
static LRESULT CALLBACK scale_proc(HWND h, UINT m, WPARAM w, LPARAM l)
{
    if (m == WM_APP + 0x3a1) { RedrawWindow(h, NULL, NULL, RDW_INVALIDATE | RDW_ERASE | RDW_ALLCHILDREN); return 0; }
    if (scaling(h) && ((m >= WM_MOUSEFIRST && m <= WM_MOUSELAST && m != WM_MOUSEWHEEL && m != WM_MOUSEHWHEEL)))
        l = MAKELPARAM((short)(GET_X_LPARAM_(l) / sx), (short)(GET_Y_LPARAM_(l) / sy));
    if (h != device_window) for (int i = 0; i < n_extra; i++) if (extra[i] == h) return CallWindowProcA(game_proc_extra[i], h, m, w, l);
    return CallWindowProcA(game_proc, h, m, w, l);
}

/* The front-end menus are drawn with GDI straight into the window; give the window's DC
 * a scaling transform so they fill it too (BitBlt/SetDIBitsToDevice honour it). */
static LRESULT CALLBACK scale_proc(HWND h, UINT m, WPARAM w, LPARAM l);
/* Stretch the game's other windows too: one laid over the main window at the game's
 * resolution (the front-end menus), and any window or control on top of a stretched one
 * (dialogs and their buttons). Their positions and sizes are in game pixels. */
static BOOL CALLBACK adopt_child_cb(HWND h, LPARAM l);
static void adopt(HWND h)
{
    RECT r, c; POINT o; HWND parent, owner; BOOL child, over_bb, over_scaled;
    if (!keep_desktop || !device_window || !h || h == device_window || is_extra(h) || n_extra >= ARRAYSIZE(extra) || (sx == 1 && sy == 1)) return;
    if (GetWindowThreadProcessId(h, NULL) != GetWindowThreadProcessId(device_window, NULL)) return;
    child = (GetWindowLongA(h, GWL_STYLE) & WS_CHILD) != 0;
    parent = child ? GetParent(h) : NULL; owner = GetWindow(h, GW_OWNER);
    GetClientRect(h, &c);
    over_bb = !child && c.right == (LONG)bb_w && c.bottom == (LONG)bb_h;
    over_scaled = (parent && (parent == device_window || is_extra(parent))) || (!child && owner && (owner == device_window || is_extra(owner)));
    if (!over_bb && !over_scaled) return;
    extra[n_extra] = h;
    game_proc_extra[n_extra] = (WNDPROC)SetWindowLongPtrA(h, GWLP_WNDPROC, (LONG_PTR)scale_proc);
    n_extra++;
    GetWindowRect(h, &r);
    if (child)
    {
        POINT p = { r.left, r.top };
        ScreenToClient(parent, &p);
        SetWindowPos(h, NULL, (int)(p.x * sx), (int)(p.y * sy), (int)((r.right - r.left) * sx + 0.5), (int)((r.bottom - r.top) * sy + 0.5), SWP_NOZORDER | SWP_NOACTIVATE);
    }
    else if (over_bb)
    {
        o = origin();
        SetWindowPos(h, NULL, o.x, o.y, (int)(bb_w * sx + 0.5), (int)(bb_h * sy + 0.5), SWP_NOZORDER | SWP_NOACTIVATE);
    }
    else
    {
        /* a dialog: keep its centre, stay inside the game window */
        RECT g; int w = (int)((r.right - r.left) * sx + 0.5), ht = (int)((r.bottom - r.top) * sy + 0.5);
        int x = (r.left + r.right) / 2 - w / 2, y = (r.top + r.bottom) / 2 - ht / 2;
        GetWindowRect(device_window, &g);
        if (x + w > g.right) x = g.right - w;
        if (y + ht > g.bottom) y = g.bottom - ht;
        if (x < g.left) x = g.left;
        if (y < g.top) y = g.top;
        SetWindowPos(h, NULL, x, y, w, ht, SWP_NOZORDER | SWP_NOACTIVATE);
    }
    EnumChildWindows(h, adopt_child_cb, 0);
    PostMessageA(h, WM_APP + 0x3a1, 0, 0);   /* repaint everything once the current paint is over */
}
static BOOL CALLBACK adopt_child_cb(HWND h, LPARAM l) { if (GetParent(h) && is_extra(GetParent(h))) adopt(h); return TRUE; }

static void adopt_all(void);
static HDC scale_dc(HWND h, HDC dc)
{
    if (adopt_all_later) { adopt_all_later = FALSE; adopt_all(); }
    adopt(h);
    if (dc && scaling(h))
    {
        XFORM x = { (FLOAT)sx, 0, 0, (FLOAT)sy, 0, 0 };
        SetGraphicsMode(dc, GM_ADVANCED);
        SetWorldTransform(dc, &x);
        SetStretchBltMode(dc, HALFTONE);
    }
    return dc;
}
static HDC WINAPI my_GetDC(HWND h) { return scale_dc(h, GetDC(h)); }
static HDC WINAPI my_BeginPaint(HWND h, PAINTSTRUCT *ps) { return scale_dc(h, BeginPaint(h, ps)); }
static int WINAPI my_ReleaseDC(HWND h, HDC dc)
{
    if (dc && scaling(h)) { ModifyWorldTransform(dc, NULL, MWT_IDENTITY); SetGraphicsMode(dc, GM_COMPATIBLE); }
    return ReleaseDC(h, dc);
}

static HWND WINAPI my_CreateWindowExA(DWORD ex, LPCSTR cls, LPCSTR name, DWORD style, int x, int y, int w, int h,
                                      HWND parent, HMENU menu, HINSTANCE inst, LPVOID param)
{
    BOOL over = keep_desktop && device_window && (sx != 1 || sy != 1) && w > 0 && h > 0 && w != CW_USEDEFAULT &&
                (parent == device_window || (!parent && !(style & WS_CHILD)));
    HWND hwnd;
    if (over)
    {
        if (style & WS_CHILD) { x = (int)(x * sx); y = (int)(y * sy); }
        else { POINT o = origin(); x = o.x + (int)(x * sx); y = o.y + (int)(y * sy); }
        w = (int)(w * sx + 0.5); h = (int)(h * sy + 0.5);
    }
    hwnd = CreateWindowExA(ex, cls, name, style, x, y, w, h, parent, menu, inst, param);
    if (over && hwnd && n_extra < ARRAYSIZE(extra))
    {
        extra[n_extra++] = hwnd;
        if (!game_proc_extra[n_extra - 1])
            game_proc_extra[n_extra - 1] = (WNDPROC)SetWindowLongPtrA(hwnd, GWLP_WNDPROC, (LONG_PTR)scale_proc);
    }
    return hwnd;
}

/* Repaint rectangles come in game coordinates. */
static const RECT *scale_rect(HWND h, const RECT *r, RECT *out)
{
    if (!r || !scaling(h)) return r;
    out->left = (LONG)(r->left * sx); out->top = (LONG)(r->top * sy);
    out->right = (LONG)(r->right * sx + 0.999); out->bottom = (LONG)(r->bottom * sy + 0.999);
    return out;
}
static BOOL WINAPI my_InvalidateRect(HWND h, const RECT *r, BOOL erase) { RECT t; return InvalidateRect(h, scale_rect(h, r, &t), erase); }
static BOOL WINAPI my_ValidateRect(HWND h, const RECT *r) { RECT t; return ValidateRect(h, scale_rect(h, r, &t)); }
static BOOL WINAPI my_RedrawWindow(HWND h, const RECT *r, HRGN rgn, UINT f) { RECT t; return RedrawWindow(h, scale_rect(h, r, &t), rgn, f); }

/* SetDIBitsToDevice ignores the world transform; StretchDIBits honours it. */
static int WINAPI my_SetDIBitsToDevice(HDC dc, int xd, int yd, DWORD w, DWORD h, int xs, int ys, UINT start, UINT lines,
                                       const void *bits, const BITMAPINFO *bmi, UINT usage)
{
    HWND win = WindowFromDC(dc);
    LONG bh = bmi->bmiHeader.biHeight < 0 ? -bmi->bmiHeader.biHeight : bmi->bmiHeader.biHeight;
    if (win && scaling(win) && start == 0 && lines >= (UINT)bh)
        return StretchDIBits(dc, xd, yd, w, h, xs, ys, w, h, bits, bmi, usage, SRCCOPY) ? (int)lines : 0;
    return SetDIBitsToDevice(dc, xd, yd, w, h, xs, ys, start, lines, bits, bmi, usage);
}

static BOOL WINAPI my_ShowWindow(HWND h, int cmd) { adopt(h); return ShowWindow(h, cmd); }
static BOOL CALLBACK adopt_cb(HWND h, LPARAM l) { adopt(h); return TRUE; }
static void adopt_all(void) { if (device_window) EnumThreadWindows(GetWindowThreadProcessId(device_window, NULL), adopt_cb, 0); }

static void patch_imports(void)
{
    static const struct { const char *name; void *fn; } hooks[] = {
        {"GetCursorPos", my_GetCursorPos}, {"SetCursorPos", my_SetCursorPos}, {"GetClientRect", my_GetClientRect},
        {"ScreenToClient", my_ScreenToClient}, {"ClientToScreen", my_ClientToScreen},
        {"SetWindowPos", my_SetWindowPos}, {"MoveWindow", my_MoveWindow},
        {"CreateWindowExA", my_CreateWindowExA}, {"GetDC", my_GetDC}, {"SetDIBitsToDevice", my_SetDIBitsToDevice},
        {"ShowWindow", my_ShowWindow}, {"InvalidateRect", my_InvalidateRect}, {"ValidateRect", my_ValidateRect}, {"RedrawWindow", my_RedrawWindow}, {"BeginPaint", my_BeginPaint}, {"ReleaseDC", my_ReleaseDC},
    };
    BYTE *b = (BYTE *)GetModuleHandleA(NULL);
    IMAGE_NT_HEADERS *nt = (IMAGE_NT_HEADERS *)(b + ((IMAGE_DOS_HEADER *)b)->e_lfanew);
    IMAGE_DATA_DIRECTORY d = nt->OptionalHeader.DataDirectory[IMAGE_DIRECTORY_ENTRY_IMPORT];
    for (IMAGE_IMPORT_DESCRIPTOR *imp = (void *)(b + d.VirtualAddress); imp->Name; imp++)
    {
        IMAGE_THUNK_DATA *oft, *ft;
        BOOL gdi = !lstrcmpiA((char *)(b + imp->Name), "GDI32.dll");
        if (lstrcmpiA((char *)(b + imp->Name), "USER32.dll") && !gdi) continue;
        oft = (void *)(b + imp->OriginalFirstThunk); ft = (void *)(b + imp->FirstThunk);
        for (; oft->u1.AddressOfData; oft++, ft++)
        {
            const char *n;
            if (oft->u1.Ordinal & IMAGE_ORDINAL_FLAG) continue;
            n = (char *)((IMAGE_IMPORT_BY_NAME *)(b + oft->u1.AddressOfData))->Name;
            for (int i = 0; i < ARRAYSIZE(hooks); i++)
                if (!lstrcmpA(n, hooks[i].name))
                {
                    DWORD old;
                    VirtualProtect(&ft->u1.Function, 4, PAGE_READWRITE, &old);
                    ft->u1.Function = (DWORD)hooks[i].fn;
                    VirtualProtect(&ft->u1.Function, 4, old, &old);
                }
        }
    }
}

static void read_settings(void)
{
    WCHAR exe[MAX_PATH], key[MAX_PATH + 64], val[8], val2[32], *name;
    DWORD sz = sizeof(val);
    GetModuleFileNameW(NULL, exe, MAX_PATH);
    name = wcsrchr(exe, L'\\'); name = name ? name + 1 : exe;
    wsprintfW(key, L"Software\\Wine\\AppDefaults\\%s\\GameShim", name);
    if (!RegGetValueW(HKEY_CURRENT_USER, key, L"KeepDesktop", RRF_RT_REG_SZ, NULL, val, &sz))
        keep_desktop = val[0] == 'y' || val[0] == 'Y' || val[0] == '1';
    sz = sizeof(val2);
    if (!RegGetValueW(HKEY_CURRENT_USER, key, L"WindowSize", RRF_RT_REG_SZ, NULL, val2, &sz))
        swscanf(val2, L"%dx%d", &win_w, &win_h);
    if (keep_desktop) patch_imports();
}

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
    if (keep_desktop)
    {
        int w, h; desk_size(&w, &h);
        bb_w = pp->BackBufferWidth; bb_h = pp->BackBufferHeight;
        sx = (double)w / bb_w; sy = (double)h / bb_h;
        if (device_window)
        {
            fill_desktop(device_window);
            if (!game_proc) game_proc = (WNDPROC)SetWindowLongPtrA(device_window, GWLP_WNDPROC, (LONG_PTR)scale_proc);
            adopt_all_later = TRUE;
        }
    }
    else
    {
        dm.dmFields = DM_PELSWIDTH | DM_PELSHEIGHT;
        dm.dmPelsWidth = pp->BackBufferWidth;
        dm.dmPelsHeight = pp->BackBufferHeight;
        ChangeDisplaySettingsExW(NULL, &dm, NULL, CDS_FULLSCREEN, NULL);
        if (device_window)
            SetWindowPos(device_window, HWND_TOP, 0, 0, pp->BackBufferWidth, pp->BackBufferHeight,
                         SWP_NOACTIVATE | SWP_NOOWNERZORDER);
    }
    pp->Windowed = TRUE;
    pp->FullScreen_RefreshRateInHz = 0;
    pp->FullScreen_PresentationInterval = 0;
}

static HRESULT WINAPI my_reset(IDirect3DDevice8 *dev, D3DPRESENT_PARAMETERS *pp)
{
    make_windowed(pp, device_window);
    return real_reset(dev, pp);
}

static HRESULT WINAPI my_present(IDirect3DDevice8 *dev, const RECT *src, const RECT *dst, HWND w, const RGNDATA *dirty)
{
    RECT c;
    if (scaling(device_window) && !dst && GetClientRect(device_window, &c)) dst = &c;   /* stretch to the window */
    return real_present(dev, src, dst, w, dirty);
}

static HRESULT WINAPI my_create_device(IDirect3D8 *d3d, UINT adapter, D3DDEVTYPE type, HWND focus,
                                       DWORD flags, D3DPRESENT_PARAMETERS *pp, IDirect3DDevice8 **out)
{
    HRESULT hr;
    make_windowed(pp, focus);
    hr = real_create_device(d3d, adapter, type, focus, flags, pp, out);
    if (SUCCEEDED(hr) && out && *out)
    {
        patch(*(void ***)*out, 14, my_reset, (void **)&real_reset);
        if (keep_desktop) patch(*(void ***)*out, 15, my_present, (void **)&real_present);
    }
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
    static BOOL once;
    IDirect3D8 *d3d;
    if (!once) { once = TRUE; read_settings(); }
    d3d = create ? create(sdk) : NULL;
    if (d3d) patch(*(void ***)d3d, 15, my_create_device, (void **)&real_create_device);
    return d3d;
}

#define FWD(name, ret, args, call) \
    ret WINAPI name args { ret (WINAPI *f) args = (void *)GetProcAddress(real_dll(), #name); return f call; }
FWD(ValidatePixelShader, HRESULT, (DWORD *a, DWORD *b, BOOL c, char **d), (a, b, c, d))
FWD(ValidateVertexShader, HRESULT, (DWORD *a, DWORD *b, DWORD *c, BOOL d, char **e), (a, b, c, d, e))
void WINAPI DebugSetMute(void) { void (WINAPI *f)(void) = (void *)GetProcAddress(real_dll(), "DebugSetMute"); if (f) f(); }
