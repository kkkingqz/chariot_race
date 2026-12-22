#!/usr/bin/env bash
# Builds RaceViewer-<version>-x86_64.AppImage: the Flutter viewer, the race-cli host
# and the race fixtures, so `--live` shows a real race without a separate checkout.
#
#   tools/build_appimage.sh [--out DIR] [--version V] [--appimagetool PATH] [--skip-builds]
#
# Needs: flutter (Linux desktop enabled), cmake, a C++20 compiler, curl, sha256sum and
# desktop-file-validate (package desktop-file-utils), which appimagetool requires.
# GTK 3 and glibc come from the target system, as for any Flutter Linux app; the
# AppImage runs on systems whose glibc is not older than the build machine's.
set -euo pipefail

ROOT=$(cd "$(dirname "$0")/.." && pwd)
APP="$ROOT/viewer/apps/race_viewer"
OUT="$ROOT/out/appimage"
VERSION=$(git -C "$ROOT" describe --tags --always --dirty 2>/dev/null || echo dev)
TOOL=""
SKIP_BUILDS=0

# appimagetool is pinned by version and checksum.
TOOL_VERSION=1.9.0
TOOL_URL="https://github.com/AppImage/appimagetool/releases/download/$TOOL_VERSION/appimagetool-x86_64.AppImage"
TOOL_SHA256=46fdd785094c7f6e545b61afcfb0f3d98d8eab243f644b4b17698c01d06083d1

while [ $# -gt 0 ]; do
    case "$1" in
    --out) OUT=$2; shift 2 ;;
    --version) VERSION=$2; shift 2 ;;
    --appimagetool) TOOL=$2; shift 2 ;;
    --skip-builds) SKIP_BUILDS=1; shift ;;
    -h|--help) sed -n '2,10p' "$0"; exit 0 ;;
    *) echo "unknown argument: $1" >&2; exit 2 ;;
    esac
done

if [ "$(uname -m)" != x86_64 ]; then
    echo "x86_64 only" >&2
    exit 1
fi

command -v desktop-file-validate >/dev/null || {
    echo "desktop-file-validate is missing (install desktop-file-utils)" >&2
    exit 1
}

mkdir -p "$OUT"
OUT=$(cd "$OUT" && pwd)
CLI_BUILD="$OUT/cli-build"
APPDIR="$OUT/RaceViewer.AppDir"

if [ "$SKIP_BUILDS" -eq 0 ]; then
    cmake -S "$ROOT" -B "$CLI_BUILD" -DCMAKE_BUILD_TYPE=Release \
        -DRACE_BUILD_CLI=ON -DRACE_BUILD_JSON=ON -DRACE_BUILD_PRESENTATION=ON
    cmake --build "$CLI_BUILD" --target race-cli --parallel
    (cd "$APP" && flutter build linux --release)
fi

BUNDLE="$APP/build/linux/x64/release/bundle"
CLI="$CLI_BUILD/race-cli"
[ -x "$BUNDLE/race_viewer" ] || { echo "no Flutter bundle at $BUNDLE" >&2; exit 1; }
[ -x "$CLI" ] || { echo "no race-cli at $CLI" >&2; exit 1; }

rm -rf "$APPDIR"
mkdir -p "$APPDIR/usr/bin" "$APPDIR/usr/lib/race_viewer" "$APPDIR/usr/share/chariot-race"
cp -a "$BUNDLE/." "$APPDIR/usr/lib/race_viewer/"
cp "$CLI" "$APPDIR/usr/bin/race-cli"
strip "$APPDIR/usr/bin/race-cli" 2>/dev/null || true
cp -a "$ROOT/fixtures" "$APPDIR/usr/share/chariot-race/fixtures"
rm -f "$APPDIR/usr/share/chariot-race/fixtures/"*.hpp
if [ -f "$ROOT/LICENSE" ]; then cp "$ROOT/LICENSE" "$APPDIR/usr/share/chariot-race/"; fi
cp "$ROOT/viewer/NOTICE.md" "$APPDIR/usr/share/chariot-race/NOTICE.md"

SRC="$APP/linux/appimage"
install -m 755 "$SRC/AppRun" "$APPDIR/AppRun"
cp "$SRC/race_viewer.desktop" "$APPDIR/race_viewer.desktop"
cp "$SRC/race_viewer.png" "$APPDIR/race_viewer.png"
ln -sf race_viewer.png "$APPDIR/.DirIcon"

if [ -z "$TOOL" ]; then
    TOOL="$OUT/appimagetool-$TOOL_VERSION"
    if [ ! -x "$TOOL" ]; then
        curl -fL --retry 3 -o "$TOOL.part" "$TOOL_URL"
        echo "$TOOL_SHA256  $TOOL.part" | sha256sum -c -
        chmod +x "$TOOL.part"
        mv "$TOOL.part" "$TOOL"
    fi
fi

TARGET="$OUT/RaceViewer-$VERSION-x86_64.AppImage"
# Extract-and-run works where FUSE is missing (containers, CI).
ARCH=x86_64 VERSION="$VERSION" "$TOOL" --appimage-extract-and-run --no-appstream "$APPDIR" "$TARGET"
(cd "$OUT" && sha256sum "$(basename "$TARGET")" > "$(basename "$TARGET").sha256")
echo "$TARGET"
