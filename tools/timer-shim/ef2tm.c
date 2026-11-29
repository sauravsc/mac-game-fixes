// Timer shim for old games on long-uptime Macs: makes timeGetTime/GetTickCount start
// near zero when the game starts, so values stay below 2^31 for signed-int comparisons.
#include <windows.h>
#include <mmsystem.h>
static DWORD base_tgt, base_gtc;
static DWORD (WINAPI *real_tgt)(void);
static MMRESULT (WINAPI *real_tbp)(UINT);
static DWORD (WINAPI *real_gtc)(void);
#define START 10000u
__declspec(dllexport) DWORD WINAPI timeGetTime(void){ return real_tgt() - base_tgt + START; }
__declspec(dllexport) MMRESULT WINAPI timeBeginPeriod(UINT p){ return real_tbp(p); }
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
BOOL WINAPI DllMain(HINSTANCE h, DWORD r, LPVOID x){
  if(r==DLL_PROCESS_ATTACH){
    HMODULE w=LoadLibraryA("winmm.dll"), k=GetModuleHandleA("kernel32.dll");
    real_tgt=(void*)GetProcAddress(w,"timeGetTime"); real_tbp=(void*)GetProcAddress(w,"timeBeginPeriod"); real_gtc=(void*)GetProcAddress(k,"GetTickCount");
    base_tgt=real_tgt(); base_gtc=real_gtc(); patch_iat(GetModuleHandleA(NULL));
  } return TRUE; }
