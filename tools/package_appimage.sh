#!/usr/bin/env bash
# Builds ChariotRace-<version>-x86_64.AppImage: the Flutter viewer (race_viewer)
# and race-cli in one file for Linux x64.
#
#   ./ChariotRace-x86_64.AppImage                 opens the viewer (built-in demo)
#   ./ChariotRace-x86_64.AppImage race.jsonl      opens a recorded stream
#   ./ChariotRace-x86_64.AppImage --run race-cli present-demo --pace 1
#                                                 live mode with the bundled CLI
#   ./ChariotRace-x86_64.AppImage cli <args>      runs race-cli itself
#
# Needs: CMake and a C++20 compiler, the Flutter SDK with Linux desktop
# (GTK 3 development files), appimagetool and rsvg-convert. Environment:
#   VERSION            version in the file name (default: dev)
#   OUT                output folder (default: <repo>/dist)
#   APPIMAGETOOL       appimagetool command (default: appimagetool)
#   APPIMAGE_RUNTIME   path to a type2 runtime file, so appimagetool works offline
set -euo pipefail

ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
VERSION="${VERSION:-dev}"
OUT="${OUT:-$ROOT/dist}"
APPIMAGETOOL="${APPIMAGETOOL:-appimagetool}"
WORK="$ROOT/build-appimage"
APPDIR="$WORK/ChariotRace.AppDir"

echo "== race-cli (Release)"
cmake -S "$ROOT" -B "$WORK/cmake" -DCMAKE_BUILD_TYPE=Release >/dev/null
cmake --build "$WORK/cmake" --target race-cli -j "$(nproc)"

echo "== race_viewer (Flutter, release)"
(cd "$ROOT/viewer/apps/race_viewer" && flutter pub get >/dev/null && flutter build linux --release)
BUNDLE="$ROOT/viewer/apps/race_viewer/build/linux/x64/release/bundle"

echo "== AppDir"
rm -rf "${APPDIR:?}"
mkdir -p "$APPDIR/usr/bin" "$APPDIR/usr/lib/race_viewer" "$APPDIR/usr/share/applications" \
         "$APPDIR/usr/share/icons/hicolor/256x256/apps"
cp "$WORK/cmake/race-cli" "$APPDIR/usr/bin/race-cli"
strip "$APPDIR/usr/bin/race-cli" || true
cp -a "$BUNDLE/." "$APPDIR/usr/lib/race_viewer/"
cp "$ROOT/LICENSE" "$APPDIR/usr/share/LICENSE" 2>/dev/null || true
cp "$ROOT/viewer/NOTICE.md" "$APPDIR/usr/share/NOTICE.md" 2>/dev/null || true

cat > "$APPDIR/AppRun" <<'EOF'
#!/bin/sh
# Chariot Race: the viewer by default, race-cli with "cli" as the first argument.
HERE="$(dirname "$(readlink -f "$0")")"
export PATH="$HERE/usr/bin:$PATH"
if [ "${1:-}" = "cli" ]; then
    shift
    exec "$HERE/usr/bin/race-cli" "$@"
fi
exec "$HERE/usr/lib/race_viewer/race_viewer" "$@"
EOF
chmod +x "$APPDIR/AppRun"

cat > "$APPDIR/chariot-race.desktop" <<'EOF'
[Desktop Entry]
Type=Application
Name=Chariot Race
Comment=Chariot race simulation viewer
Exec=race_viewer
Icon=chariot-race
Categories=Game;Simulation;
Terminal=false
EOF
cp "$APPDIR/chariot-race.desktop" "$APPDIR/usr/share/applications/"
rsvg-convert -w 256 -h 256 --keep-aspect-ratio \
    "$ROOT/viewer/design/symbols/crew/chariot-quadriga.svg" -o "$APPDIR/chariot-race.png"
cp "$APPDIR/chariot-race.png" "$APPDIR/usr/share/icons/hicolor/256x256/apps/chariot-race.png"
ln -sf chariot-race.png "$APPDIR/.DirIcon"

echo "== AppImage"
mkdir -p "$OUT"
TARGET="$OUT/ChariotRace-$VERSION-x86_64.AppImage"
RUNTIME_ARGS=()
if [ -n "${APPIMAGE_RUNTIME:-}" ]; then RUNTIME_ARGS=(--runtime-file "$APPIMAGE_RUNTIME"); fi
ARCH=x86_64 "$APPIMAGETOOL" --no-appstream "${RUNTIME_ARGS[@]}" "$APPDIR" "$TARGET"
echo "Built $TARGET"
