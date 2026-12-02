/* releasekeys.exe: releases modifier keys that Wine thinks are still held.
 *
 * CrossOver maps the Mac Command key to Windows Alt. After Cmd+Tab away from a Wine window,
 * Wine never sees Command come back up, so Alt stays "down" for every program in the bottle
 * (the wineserver keeps the key state). Typed letters then arrive as WM_SYSCHAR (Alt+letter)
 * and text fields stay empty. This sends a key-up for each modifier Wine reports as down.
 * Build: x86_64-w64-mingw32-gcc -O2 -mwindows -o releasekeys.exe releasekeys.c */
#include <windows.h>

int WINAPI WinMain(HINSTANCE a, HINSTANCE b, LPSTR c, int d)
{
    static const WORD keys[] = { VK_LMENU, VK_RMENU, VK_LCONTROL, VK_RCONTROL,
                                 VK_LSHIFT, VK_RSHIFT, VK_LWIN, VK_RWIN };
    INPUT in[8];
    UINT n = 0;
    for (int i = 0; i < 8; i++)
        if (GetAsyncKeyState(keys[i]) & 0x8000) {
            ZeroMemory(&in[n], sizeof in[n]);
            in[n].type = INPUT_KEYBOARD;
            in[n].ki.wVk = keys[i];
            in[n].ki.dwFlags = KEYEVENTF_KEYUP;
            n++;
        }
    if (n) SendInput(n, in, sizeof(INPUT));
    return (int)n;
}
