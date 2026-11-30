// Timer shim for old games on long-uptime Macs: makes timeGetTime/GetTickCount start
// near zero when the game starts, so values stay below 2^31 for signed-int comparisons.
// It also enforces Wine's per-app virtual desktop (AppDefaults\<exe>\Explorer\Desktop),
// which Wine ignores when a launcher (such as CrossOver's app shortcut) passes its own
// desktop to the game.
#include <windows.h>
#include <mmsystem.h>
static DWORD base_tgt, base_gtc;
static DWORD (WINAPI *real_tgt)(void);
static DWORD (WINAPI *real_gtc)(void);
#define START 10000u
DWORD WINAPI timeGetTime(void){ return real_tgt() - base_tgt + START; }
static DWORD WINAPI my_GetTickCount(void){ return real_gtc() - base_gtc + START; }
/* Optional mouse scaling (AppDefaults\<exe>\GameShim\MouseScale, e.g. "0.25"). Quake-style
 * engines read the mouse as GetCursorPos() minus the point they last SetCursorPos()'d to.
 * In a Retina bottle those are pixels (2 per point), and the menus then stretch them
 * again, so the cursor runs several times faster than on the desktop. Scale the movement
 * the game sees, keeping the fractions so slow moves aren't lost. */
static double mouse_scale;
static POINT last_real;      /* real cursor at the last call */
static double vx, vy;        /* position the game is shown */
static BOOL (WINAPI *real_gcp)(LPPOINT);
static BOOL (WINAPI *real_scp)(int, int);
static BOOL WINAPI my_GetCursorPos(LPPOINT p){
  POINT r; if(!real_gcp(&r)) return FALSE;
  vx += (r.x - last_real.x) * mouse_scale; vy += (r.y - last_real.y) * mouse_scale; last_real = r;
  p->x = (LONG)(vx < 0 ? vx - 0.5 : vx + 0.5); p->y = (LONG)(vy < 0 ? vy - 0.5 : vy + 0.5);
  return TRUE; }
static BOOL WINAPI my_SetCursorPos(int x, int y){
  /* keep the fractional part of the scaled movement across the warp */
  double fx = vx - (LONG)(vx < 0 ? vx - 0.5 : vx + 0.5), fy = vy - (LONG)(vy < 0 ? vy - 0.5 : vy + 0.5);
  BOOL ok = real_scp(x, y); last_real.x = x; last_real.y = y; vx = x + fx; vy = y + fy; return ok; }
static BOOL shim_value(const WCHAR *v, WCHAR *out, DWORD sz){
  WCHAR exe[MAX_PATH], key[MAX_PATH+64], *name;
  GetModuleFileNameW(NULL, exe, MAX_PATH); name=wcsrchr(exe,L'\\'); name=name?name+1:exe;
  wsprintfW(key, L"Software\\Wine\\AppDefaults\\%s\\GameShim", name);
  return !RegGetValueW(HKEY_CURRENT_USER, key, v, RRF_RT_REG_SZ, NULL, out, &sz);
}
static double read_scale(const WCHAR *v){
  WCHAR val[32]; double s;
  if(!shim_value(v, val, sizeof(val))) return 0;
  s = _wtof(val); return (s > 0 && s <= 10) ? s : 0;
}
/* Optional menu-only mouse scaling (GameShim\UIMouseScale). Scaling GetCursorPos (above)
 * also coarsens mouse look in game: each game count becomes several Retina pixels, so slow
 * turns step. This scales only the deltas the engine hands to the menu code:
 *  - Elite Force (stvoy.exe) loads its menus from efuix86.dll via GetUIAPI(); slot 3 of the
 *    returned function table is MouseEvent(dx, dy). The exe's GetProcAddress is hooked to
 *    wrap it.
 *  - Quake 3 VM engines (stvoyHM.exe) call VM_Call(uivm, UI_MOUSE_EVENT, dx, dy).
 *    GameShim\UIMouseCall is the hex address of that `call` instruction (E8 rel32); it is
 *    redirected through a wrapper. */
static double ui_scale, ui_rx, ui_ry;
static int ui_scaled(int d, double *r){ double v = d * ui_scale + *r; int o = (int)v; *r = v - o; return o; }
static void (__cdecl *real_ui_mouse)(int, int);
static void __cdecl my_ui_mouse(int dx, int dy){ real_ui_mouse(ui_scaled(dx, &ui_rx), ui_scaled(dy, &ui_ry)); }
static void ** (__cdecl *real_getuiapi)(void *, void *, void *, void *);
static void ** __cdecl my_getuiapi(void *a, void *b, void *c, void *d){
  void **t = real_getuiapi(a, b, c, d);
  if(t && t[3] != (void *)my_ui_mouse){ real_ui_mouse = t[3]; t[3] = (void *)my_ui_mouse; }
  return t; }
static FARPROC (WINAPI *real_gpa)(HMODULE, LPCSTR);
static FARPROC WINAPI my_GetProcAddress(HMODULE m, LPCSTR n){
  FARPROC f = real_gpa(m, n);
  if(f && HIWORD((DWORD)n) && !strcmp(n, "GetUIAPI")){ real_getuiapi = (void *)f; return (FARPROC)my_getuiapi; }
  return f; }
static int (__cdecl *real_vmcall)(int, int, int, int);
static int __cdecl my_vmcall(int vm, int cmd, int dx, int dy){ return real_vmcall(vm, cmd, ui_scaled(dx, &ui_rx), ui_scaled(dy, &ui_ry)); }
static void patch_ui_call(void){
  WCHAR val[32]; BYTE *p; DWORD old;
  if(!shim_value(L"UIMouseCall", val, sizeof(val))) return;
  p = (BYTE *)wcstoul(val, NULL, 16);
  if(IsBadReadPtr(p, 5) || p[0] != 0xE8) return;
  real_vmcall = (void *)(p + 5 + *(INT32 *)(p + 1));
  VirtualProtect(p, 5, PAGE_EXECUTE_READWRITE, &old);
  *(INT32 *)(p + 1) = (INT32)((BYTE *)my_vmcall - (p + 5));
  VirtualProtect(p, 5, old, &old); FlushInstructionCache(GetCurrentProcess(), p, 5);
}
static void patch_one(IMAGE_THUNK_DATA *ft, void *fn){ DWORD old; VirtualProtect(&ft->u1.Function,4,PAGE_READWRITE,&old); ft->u1.Function=(DWORD)fn; VirtualProtect(&ft->u1.Function,4,old,&old); }
static void patch_iat(HMODULE exe){
  BYTE *b=(BYTE*)exe; IMAGE_NT_HEADERS *nt=(IMAGE_NT_HEADERS*)(b+((IMAGE_DOS_HEADER*)b)->e_lfanew);
  IMAGE_DATA_DIRECTORY d=nt->OptionalHeader.DataDirectory[IMAGE_DIRECTORY_ENTRY_IMPORT];
  HMODULE u=GetModuleHandleA("user32.dll");
  real_gcp=(void*)GetProcAddress(u,"GetCursorPos"); real_scp=(void*)GetProcAddress(u,"SetCursorPos");
  real_gpa=(void*)GetProcAddress(GetModuleHandleA("kernel32.dll"),"GetProcAddress");
  if(mouse_scale){ real_gcp(&last_real); vx=last_real.x; vy=last_real.y; }
  for(IMAGE_IMPORT_DESCRIPTOR *imp=(void*)(b+d.VirtualAddress); imp->Name; imp++){
    BOOL k32=!_stricmp((char*)(b+imp->Name),"KERNEL32.dll"), u32=!_stricmp((char*)(b+imp->Name),"USER32.dll");
    if(!k32 && !(u32 && mouse_scale)) continue;
    IMAGE_THUNK_DATA *oft=(void*)(b+imp->OriginalFirstThunk), *ft=(void*)(b+imp->FirstThunk);
    for(; oft->u1.AddressOfData; oft++, ft++){
      if(oft->u1.Ordinal & IMAGE_ORDINAL_FLAG) continue;
      const char *n=(char*)((IMAGE_IMPORT_BY_NAME*)(b+oft->u1.AddressOfData))->Name;
      if(k32 && !strcmp(n,"GetTickCount")) patch_one(ft, my_GetTickCount);
      if(k32 && ui_scale && !strcmp(n,"GetProcAddress")) patch_one(ft, my_GetProcAddress);
      if(u32 && !strcmp(n,"GetCursorPos")) patch_one(ft, my_GetCursorPos);
      if(u32 && !strcmp(n,"SetCursorPos")) patch_one(ft, my_SetCursorPos);
    } }
}
static void enforce_desktop(void){
  WCHAR exe[MAX_PATH], key[MAX_PATH+64], want[64], cur[64], *name; DWORD sz=sizeof(want), n;
  HDESK d;
  GetModuleFileNameW(NULL, exe, MAX_PATH); name=wcsrchr(exe,L'\\'); name=name?name+1:exe;
  wsprintfW(key, L"Software\\Wine\\AppDefaults\\%s\\Explorer", name);
  if(RegGetValueW(HKEY_CURRENT_USER, key, L"Desktop", RRF_RT_REG_SZ, NULL, want, &sz)) return;
  d=GetThreadDesktop(GetCurrentThreadId());
  if(d && GetUserObjectInformationW(d, UOI_NAME, cur, sizeof(cur), &n) && !lstrcmpiW(cur, want)) return;
  if((d=CreateDesktopW(want, NULL, NULL, 0, GENERIC_ALL, NULL))) SetThreadDesktop(d);
}
BOOL WINAPI DllMain(HINSTANCE h, DWORD r, LPVOID x){
  if(r==DLL_PROCESS_ATTACH){
    HMODULE w=LoadLibraryA("winmm.dll"), k=GetModuleHandleA("kernel32.dll");
    real_tgt=(void*)GetProcAddress(w,"timeGetTime"); real_gtc=(void*)GetProcAddress(k,"GetTickCount");
    base_tgt=real_tgt(); base_gtc=real_gtc(); mouse_scale=read_scale(L"MouseScale"); ui_scale=read_scale(L"UIMouseScale");
    patch_iat(GetModuleHandleA(NULL)); if(ui_scale) patch_ui_call();
    enforce_desktop();
  } return TRUE; }
