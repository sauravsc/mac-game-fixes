#!/usr/bin/env bash
# Fix Star Wars: Galactic Battlegrounds Saga (Steam) under CrossOver on macOS.
#   ./fix.sh [BOTTLE]          apply the fix (default bottle: Steam)
#   ./fix.sh --undo [BOTTLE]   restore the original videos and remove cnc-ddraw
set -euo pipefail

UNDO=0
if [[ "${1:-}" == "--undo" ]]; then UNDO=1; shift; fi
BOTTLE="${1:-Steam}"

BOTTLE_DIR="$HOME/Library/Application Support/CrossOver/Bottles/$BOTTLE"
GAME_DIR="$BOTTLE_DIR/drive_c/Program Files (x86)/Steam/steamapps/common/STAR WARS - Galactic Battlegrounds Saga/Game"
CNC_URL="https://github.com/FunkyFr3sh/cnc-ddraw/releases/latest/download/cnc-ddraw.zip"
VIDEOS=(xlogo1 xintro)
EXES=(battlegrounds_x1.exe Battlegrounds.exe)

WINE=""
for app in "$HOME/Applications/CrossOver.app" "/Applications/CrossOver.app"; do
  if [[ -x "$app/Contents/SharedSupport/CrossOver/bin/wine" ]]; then
    WINE="$app/Contents/SharedSupport/CrossOver/bin/wine"; break
  fi
done

die() { echo "error: $*" >&2; exit 1; }
[[ -n "$WINE" ]] || die "CrossOver.app not found in ~/Applications or /Applications"
[[ -d "$GAME_DIR" ]] || die "game not found at: $GAME_DIR"

if [[ $UNDO -eq 1 ]]; then
  for v in "${VIDEOS[@]}"; do
    if [[ -f "$GAME_DIR/$v.avi.iv50-backup" ]]; then
      mv -f "$GAME_DIR/$v.avi.iv50-backup" "$GAME_DIR/$v.avi"
      echo "restored $v.avi"
    fi
  done
  rm -rf "$GAME_DIR/ddraw.dll" "$GAME_DIR/ddraw.ini" "$GAME_DIR/Shaders"
  for e in "${EXES[@]}"; do
    "$WINE" --bottle "$BOTTLE" reg delete "HKCU\\Software\\Wine\\AppDefaults\\$e\\DllOverrides" /v ddraw /f >/dev/null 2>&1 || true
    "$WINE" --bottle "$BOTTLE" reg delete "HKCU\\Software\\Wine\\AppDefaults\\$e\\Mac Driver" /v CaptureDisplaysForFullscreen /f >/dev/null 2>&1 || true
  done
  echo "Undo complete."
  exit 0
fi

command -v ffmpeg >/dev/null || die "ffmpeg is required (brew install ffmpeg)"
TMP="$(mktemp -d)"; trap 'rm -rf "$TMP"' EXIT

# 1. Re-encode the Indeo 5 intro videos to Cinepak (originals kept as *.iv50-backup).
for v in "${VIDEOS[@]}"; do
  src="$GAME_DIR/$v.avi"; bak="$src.iv50-backup"
  codec="$(ffprobe -v error -select_streams v:0 -show_entries stream=codec_name -of csv=p=0 "$src")"
  if [[ "$codec" != "indeo5" ]]; then
    echo "$v.avi is already '$codec', skipping"; continue
  fi
  cp "$src" "$bak"
  echo "re-encoding $v.avi to Cinepak..."
  ffmpeg -v error -y -i "$bak" -c:v cinepak -q:v 1 -pix_fmt rgb24 -c:a copy "$TMP/$v.avi"
  mv -f "$TMP/$v.avi" "$src"
done

# 2. Install cnc-ddraw with the GDI renderer and 4:3 aspect ratio.
#    renderer=gdi: with opengl, Win32 text boxes (e.g. New Player name) are hidden under
#    the GL surface on macOS, so typed text never shows.
#    maintas=true: keep the game's 4:3 shape instead of stretching to widescreen.
echo "downloading cnc-ddraw..."
curl -fsSL -o "$TMP/cnc-ddraw.zip" "$CNC_URL"
mkdir -p "$TMP/cnc" && unzip -q -o "$TMP/cnc-ddraw.zip" -d "$TMP/cnc"
cp "$TMP/cnc/ddraw.dll" "$TMP/cnc/ddraw.ini" "$GAME_DIR/"
rm -rf "$GAME_DIR/Shaders" && cp -R "$TMP/cnc/Shaders" "$GAME_DIR/"
# ddraw.ini uses CRLF line endings; only change the global [ddraw] settings near the top.
perl -pi -e 'if ($. < 60) { s/^renderer=\w+\r?$/renderer=gdi\r/; s/^maintas=false\r?$/maintas=true\r/ }' "$GAME_DIR/ddraw.ini"

# 3. Make Wine load cnc-ddraw instead of its built-in ddraw for the game exes.
for e in "${EXES[@]}"; do
  "$WINE" --bottle "$BOTTLE" reg add "HKCU\\Software\\Wine\\AppDefaults\\$e\\DllOverrides" \
    /v ddraw /t REG_SZ /d "native,builtin" /f >/dev/null
done

# 4. Capture the display while the game is fullscreen, so the auto-hiding Dock and
#    Hot Corners can't take the mouse at the screen edges (edge scrolling).
#    Cmd+Tab still switches away and releases the display.
for e in "${EXES[@]}"; do
  "$WINE" --bottle "$BOTTLE" reg add "HKCU\\Software\\Wine\\AppDefaults\\$e\\Mac Driver" \
    /v CaptureDisplaysForFullscreen /t REG_SZ /d y /f >/dev/null
done

echo "Done. Click Play in Steam."
