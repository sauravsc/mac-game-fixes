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
static void read_mouse_scale(void){
  WCHAR exe[MAX_PATH], key[MAX_PATH+64], val[32], *name; DWORD sz=sizeof(val);
  GetModuleFileNameW(NULL, exe, MAX_PATH); name=wcsrchr(exe,L'\\'); name=name?name+1:exe;
  wsprintfW(key, L"Software\\Wine\\AppDefaults\\%s\\GameShim", name);
  if(RegGetValueW(HKEY_CURRENT_USER, key, L"MouseScale", RRF_RT_REG_SZ, NULL, val, &sz)) return;
  mouse_scale = _wtof(val); if(mouse_scale <= 0 || mouse_scale > 10) mouse_scale = 0;
}
static void patch_one(IMAGE_THUNK_DATA *ft, void *fn){ DWORD old; VirtualProtect(&ft->u1.Function,4,PAGE_READWRITE,&old); ft->u1.Function=(DWORD)fn; VirtualProtect(&ft->u1.Function,4,old,&old); }
static void patch_iat(HMODULE exe){
  BYTE *b=(BYTE*)exe; IMAGE_NT_HEADERS *nt=(IMAGE_NT_HEADERS*)(b+((IMAGE_DOS_HEADER*)b)->e_lfanew);
  IMAGE_DATA_DIRECTORY d=nt->OptionalHeader.DataDirectory[IMAGE_DIRECTORY_ENTRY_IMPORT];
  HMODULE u=GetModuleHandleA("user32.dll");
  real_gcp=(void*)GetProcAddress(u,"GetCursorPos"); real_scp=(void*)GetProcAddress(u,"SetCursorPos");
  if(mouse_scale){ real_gcp(&last_real); vx=last_real.x; vy=last_real.y; }
  for(IMAGE_IMPORT_DESCRIPTOR *imp=(void*)(b+d.VirtualAddress); imp->Name; imp++){
    BOOL k32=!_stricmp((char*)(b+imp->Name),"KERNEL32.dll"), u32=!_stricmp((char*)(b+imp->Name),"USER32.dll");
    if(!k32 && !(u32 && mouse_scale)) continue;
    IMAGE_THUNK_DATA *oft=(void*)(b+imp->OriginalFirstThunk), *ft=(void*)(b+imp->FirstThunk);
    for(; oft->u1.AddressOfData; oft++, ft++){
      if(oft->u1.Ordinal & IMAGE_ORDINAL_FLAG) continue;
      const char *n=(char*)((IMAGE_IMPORT_BY_NAME*)(b+oft->u1.AddressOfData))->Name;
      if(k32 && !strcmp(n,"GetTickCount")) patch_one(ft, my_GetTickCount);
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
    base_tgt=real_tgt(); base_gtc=real_gtc(); read_mouse_scale(); patch_iat(GetModuleHandleA(NULL));
    enforce_desktop();
  } return TRUE; }
