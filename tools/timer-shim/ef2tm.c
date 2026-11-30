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
static void patch_iat(HMODULE exe){
  BYTE *b=(BYTE*)exe; IMAGE_NT_HEADERS *nt=(IMAGE_NT_HEADERS*)(b+((IMAGE_DOS_HEADER*)b)->e_lfanew);
  IMAGE_DATA_DIRECTORY d=nt->OptionalHeader.DataDirectory[IMAGE_DIRECTORY_ENTRY_IMPORT];
  for(IMAGE_IMPORT_DESCRIPTOR *imp=(void*)(b+d.VirtualAddress); imp->Name; imp++){
    if(_stricmp((char*)(b+imp->Name),"KERNEL32.dll")) continue;
    IMAGE_THUNK_DATA *oft=(void*)(b+imp->OriginalFirstThunk), *ft=(void*)(b+imp->FirstThunk);
    for(; oft->u1.AddressOfData; oft++, ft++){
      if(oft->u1.Ordinal & IMAGE_ORDINAL_FLAG) continue;
      IMAGE_IMPORT_BY_NAME *n=(void*)(b+oft->u1.AddressOfData);
      if(!strcmp((char*)n->Name,"GetTickCount")){ DWORD old; VirtualProtect(&ft->u1.Function,4,PAGE_READWRITE,&old); ft->u1.Function=(DWORD)my_GetTickCount; VirtualProtect(&ft->u1.Function,4,old,&old); }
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
    base_tgt=real_tgt(); base_gtc=real_gtc(); patch_iat(GetModuleHandleA(NULL));
    enforce_desktop();
  } return TRUE; }
