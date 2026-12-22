#!/usr/bin/env bash
# Builds RaceViewer-<version>-x86_64.AppImage: the Flutter viewer, the race-cli host
# and the race fixtures, so `--live` shows a real race without a separate checkout.
#
#   tools/build_appimage.sh [--out DIR] [--version V] [--appimagetool PATH]
#                           [--runtime-file PATH] [--skip-builds]
#
# Needs: flutter (Linux desktop enabled), cmake, a C++20 compiler, curl, sha256sum and
# desktop-file-validate (package desktop-file-utils), which appimagetool requires.
# GTK 3 and glibc come from the target system, as for any Flutter Linux app; the
# AppImage runs on systems whose glibc is not older than the build machine's.
# race-cli links libstdc++ statically, so the target's libstdc++ does not matter.
set -euo pipefail

usage() { sed -n '2,12p' "$0"; }

ROOT=$(cd "$(dirname "$0")/.." && pwd)
APP="$ROOT/viewer/apps/race_viewer"
OUT="$ROOT/out/appimage"
VERSION=$(git -C "$ROOT" describe --tags --always --dirty 2>/dev/null || echo dev)
TOOL=""
RUNTIME=""
SKIP_BUILDS=0

# appimagetool and the AppImage runtime are pinned by checksum. The runtime is
# only published as a moving "continuous" build: when it changes, the check
# fails; then review the new runtime and update RUNTIME_SHA256, or pass
# --runtime-file with a runtime you trust.
TOOL_VERSION=1.9.0
TOOL_URL="https://github.com/AppImage/appimagetool/releases/download/$TOOL_VERSION/appimagetool-x86_64.AppImage"
TOOL_SHA256=46fdd785094c7f6e545b61afcfb0f3d98d8eab243f644b4b17698c01d06083d1
RUNTIME_URL="https://github.com/AppImage/type2-runtime/releases/download/continuous/runtime-x86_64"
RUNTIME_SHA256=617aa77314d57c8b8e4fae9c3f0b35af7b30d5529cb69e98f64f92510ed98a46

value() {
    if [ $# -lt 2 ] || [ -z "$2" ]; then
        echo "$1 needs a value" >&2
        usage >&2
        exit 2
    fi
}

while [ $# -gt 0 ]; do
    case "$1" in
    --out) value "$@"; OUT=$2; shift 2 ;;
    --version) value "$@"; VERSION=$2; shift 2 ;;
    --appimagetool) value "$@"; TOOL=$2; shift 2 ;;
    --runtime-file) value "$@"; RUNTIME=$2; shift 2 ;;
    --skip-builds) SKIP_BUILDS=1; shift ;;
    -h|--help) usage; exit 0 ;;
    *) echo "unknown argument: $1" >&2; usage >&2; exit 2 ;;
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

# Downloads URL to FILE once and checks it against SHA256 on every run.
fetch_checked() {
    local url=$1 file=$2 sha=$3
    if [ ! -f "$file" ]; then
        curl -fL --retry 3 -o "$file.part" "$url"
        mv "$file.part" "$file"
    fi
    if ! echo "$sha  $file" | sha256sum -c --quiet -; then
        echo "checksum mismatch for $file (from $url)" >&2
        rm -f "$file"
        exit 1
    fi
}

mkdir -p "$OUT"
OUT=$(cd "$OUT" && pwd)
CLI_BUILD="$OUT/cli-build"
APPDIR="$OUT/RaceViewer.AppDir"

if [ "$SKIP_BUILDS" -eq 0 ]; then
    cmake -S "$ROOT" -B "$CLI_BUILD" -DCMAKE_BUILD_TYPE=Release \
        -DRACE_BUILD_CLI=ON -DRACE_BUILD_JSON=ON -DRACE_BUILD_PRESENTATION=ON \
        "-DCMAKE_EXE_LINKER_FLAGS=-static-libstdc++ -static-libgcc"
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
    fetch_checked "$TOOL_URL" "$TOOL" "$TOOL_SHA256"
    chmod +x "$TOOL"
fi
if [ -z "$RUNTIME" ]; then
    RUNTIME="$OUT/runtime-x86_64"
    fetch_checked "$RUNTIME_URL" "$RUNTIME" "$RUNTIME_SHA256"
fi

# An appimagetool that is itself an AppImage ("AI" 0x02 at offset 8) is run
# with extract-and-run, which works where FUSE is missing (containers, CI).
TOOL_CMD=("$TOOL")
if [ "$(od -An -tx1 -j8 -N3 "$TOOL" | tr -d ' \n')" = 414902 ]; then
    TOOL_CMD+=(--appimage-extract-and-run)
fi

TARGET="$OUT/RaceViewer-$VERSION-x86_64.AppImage"
ARCH=x86_64 VERSION="$VERSION" "${TOOL_CMD[@]}" --no-appstream --runtime-file "$RUNTIME" "$APPDIR" "$TARGET"
(cd "$OUT" && sha256sum "$(basename "$TARGET")" > "$(basename "$TARGET").sha256")
echo "$TARGET"
