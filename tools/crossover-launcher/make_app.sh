#!/bin/bash
# make_app.sh <output .app> <app name> <bottle> <Windows game dir> <exe name> [icon.icns]
# Set FULLSCREEN=1 to start the game in macOS full screen, and GAME_ENV="NAME=value ..."
# to pass environment variables to the game. GAME_ARGS="-applaunch 70" passes arguments to the
# exe; for Steam games use steam.exe as <exe name> and set WAIT_FOR=<game exe> (the process whose
# window is brought to the front). RELEASE_KEYS=1 releases modifier keys Wine thinks are held
# (stuck Alt after Cmd+Tab); START_STEAM=1 starts the bottle's Steam before a game that is run
# directly (with GAME_ENV="SteamAppId=<id>") instead of through steam.exe -applaunch.
# Example:
#   make_app.sh "$HOME/Applications/CrossOver/Star Trek Armada (Retina)/Star Trek Armada.app" \
#     "Star Trek Armada" "Star Trek Armada" 'C:\Program Files\GOG Galaxy\Games\Star Trek Armada' Armada.exe
set -e
OUT=$1 NAME=$2 BOTTLE=$3 DIR=$4 EXE=$5 ICON=$6
HERE=$(cd "$(dirname "$0")" && pwd)
rm -rf "$OUT"; mkdir -p "$OUT/Contents/MacOS" "$OUT/Contents/Resources"
swiftc -O -o "$OUT/Contents/MacOS/launcher" "$HERE/launcher.swift"
[ -n "$ICON" ] && cp "$ICON" "$OUT/Contents/Resources/AppIcon.icns"
P="$OUT/Contents/Info.plist"
plutil -create xml1 "$P"
plutil -insert CFBundleExecutable -string launcher "$P"
plutil -insert CFBundleName -string "$NAME" "$P"
plutil -insert CFBundleIdentifier -string "local.crossover-launcher.$(echo "$BOTTLE-${WAIT_FOR:-$EXE}" | tr -cd 'A-Za-z0-9.-')" "$P"
plutil -insert CFBundlePackageType -string APPL "$P"
plutil -insert CFBundleIconFile -string AppIcon "$P"
plutil -insert LSMinimumSystemVersion -string 11.0 "$P"
plutil -insert LauncherBottle -string "$BOTTLE" "$P"
plutil -insert LauncherWorkdir -string "$DIR" "$P"
plutil -insert LauncherExe -string "$DIR\\$EXE" "$P"
plutil -insert LauncherProcess -string "${WAIT_FOR:-$EXE}" "$P"
if [ -n "$GAME_ARGS" ]; then plutil -insert LauncherArgs -array "$P"; i=0
  for a in $GAME_ARGS; do plutil -insert LauncherArgs.$i -string "$a" "$P"; i=$((i+1)); done; fi
# GAME_ENV: space-separated NAME=value pairs, or one per line if a value contains spaces
if [ -n "$GAME_ENV" ]; then plutil -insert LauncherEnv -dictionary "$P"
  case "$GAME_ENV" in *"
"*) SEP="
";; *) SEP=" ";; esac
  printf '%s\n' "$GAME_ENV" | tr "$SEP" '\n' | while IFS= read -r kv; do [ -n "$kv" ] &&
    plutil -insert "LauncherEnv.${kv%%=*}" -string "${kv#*=}" "$P"; done; fi
[ "$FULLSCREEN" = 1 ] && plutil -insert LauncherFullScreen -bool true "$P"
# RELEASE_KEYS=1: release modifier keys stuck in Wine before starting (needs tools/release-keys)
if [ "$RELEASE_KEYS" = 1 ]; then
  RK="$HERE/../release-keys/releasekeys.exe"
  [ -f "$RK" ] || x86_64-w64-mingw32-gcc -O2 -mwindows -o "$RK" "$HERE/../release-keys/releasekeys.c"
  cp "$RK" "$OUT/Contents/Resources/"; plutil -insert LauncherReleaseKeys -bool true "$P"
fi
# START_STEAM=1: start the bottle's Steam first (for Steam games launched directly, not via -applaunch)
[ "$START_STEAM" = 1 ] && plutil -insert LauncherStartSteam -bool true "$P"
codesign --force -s - "$OUT" >/dev/null
echo "built $OUT"
