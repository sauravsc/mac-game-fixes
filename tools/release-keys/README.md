# release-keys

**Symptom:** typing does nothing in a Wine/CrossOver game (for example, a character-name
field stays empty), although Enter and arrow keys work.

**Cause:** CrossOver maps the Mac Command key to Windows Alt. When you Cmd+Tab away from a
Wine window, Wine sees Command go down, but the release goes to the macOS app switcher, so
Wine keeps Alt "held". The wineserver keeps that key state for every program in the bottle,
so it lasts until you restart the bottle. Each letter then arrives as Alt+letter
(`WM_SYSCHAR`), which text fields ignore. With `--debugmsg +key`:

```
NtUserTranslateMessage 1 -> PostMessageW(...,WM_SYSCHAR,<x>,...) for <x> in L"a"
```

and `GetAsyncKeyState(VK_LMENU)` returns `0x8001` with no key pressed.

**Quick fix by hand:** press and release Command once while the game is in front.

**Fix:** `releasekeys.exe` sends a key-up for every modifier Wine reports as held. Run it in
the bottle before starting the game:

```sh
x86_64-w64-mingw32-gcc -O2 -mwindows -o releasekeys.exe releasekeys.c
~/Applications/CrossOver.app/Contents/SharedSupport/CrossOver/bin/wine --bottle <bottle> releasekeys.exe
```

Launchers built with [tools/crossover-launcher](../crossover-launcher/) and `RELEASE_KEYS=1`
do this automatically.
