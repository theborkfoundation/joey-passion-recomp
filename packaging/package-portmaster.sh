#!/usr/bin/env bash
# Build (unless --no-build) and package the minimal private PortMaster entry:
#
#   dist/joey-portmaster/
#   dist/joey-portmaster.zip
#
# The package contains only:
#   Yu-Gi-Oh! Power of Chaos - Joey the Passion.sh
#   joey/ (joey, joey.ini, fonts/, licenses/)
#
# No game data is included. Put your own game files in
# ports/joey/gamedata/ (Joey_Pc.exe, Data.dat, Voice.dat, and optionally
# Region.dat).
#
# usage: packaging/package-portmaster.sh [--no-build]
#   --no-build   reuse the binaries already built in build/arm64/
set -euo pipefail

ROOT=$(CDPATH= cd -- "$(dirname -- "$0")/.." && pwd)
BUILD=${JOEY_BUILD_DIR:-$ROOT/build/arm64}
NO_BUILD=0
for arg in "$@"; do
    case "$arg" in
        --no-build) NO_BUILD=1 ;;
        -h|--help) sed -n '2,16p' "$0"; exit 0 ;;
        *) echo "usage: $0 [--no-build]" >&2; exit 2 ;;
    esac
done

if [ "$NO_BUILD" = 0 ]; then
    (cd "$ROOT" && make -j"$(nproc)" arm64)
fi

for b in joey; do
    [ -x "$BUILD/$b" ] || { echo "error: missing $BUILD/$b (build first)" >&2; exit 1; }
done

OUT=$ROOT/dist/joey-portmaster
ZIP=$ROOT/dist/joey-portmaster.zip
rm -rf "$OUT" "$ZIP"
mkdir -p "$OUT/joey/fonts" "$OUT/joey/licenses"

for b in joey; do
    cp "$BUILD/$b" "$OUT/joey/$b"
    if command -v aarch64-linux-gnu-strip >/dev/null 2>&1; then
        aarch64-linux-gnu-strip --strip-debug "$OUT/joey/$b"
    fi
    chmod 755 "$OUT/joey/$b"
done

cp "$ROOT/assets/fonts/Arimo.ttf" "$OUT/joey/fonts/Arimo.ttf"
cp "$ROOT/packaging/portmaster/Yu-Gi-Oh! Power of Chaos - Joey the Passion.sh" "$OUT/Yu-Gi-Oh! Power of Chaos - Joey the Passion.sh"
cp "$ROOT/packaging/portmaster/joey.ini" "$OUT/joey/joey.ini"
cp "$ROOT/assets/fonts/OFL-Arimo.txt" "$OUT/joey/licenses/LICENSE.Arimo.txt"
cp "$ROOT/LICENSE" "$OUT/joey/licenses/LICENSE.joey-passion-recomp.txt"

bash -n "$OUT/Yu-Gi-Oh! Power of Chaos - Joey the Passion.sh"
for f in "Yu-Gi-Oh! Power of Chaos - Joey the Passion.sh" joey/joey joey/joey.ini \
         joey/fonts/Arimo.ttf joey/licenses/LICENSE.Arimo.txt \
         joey/licenses/LICENSE.joey-passion-recomp.txt; do
    [ -f "$OUT/$f" ] || { echo "error: staged package missing $f" >&2; exit 1; }
done
[ "$(find "$OUT" -mindepth 1 -maxdepth 1 | wc -l)" -eq 2 ] || {
    echo "error: package should contain only the .sh file and joey/" >&2; exit 1;
}
! grep -q $'\r' "$OUT/Yu-Gi-Oh! Power of Chaos - Joey the Passion.sh" "$OUT/joey/joey.ini"

python3 - "$OUT" "$ZIP" <<'PY'
import os
import sys
import zipfile

out, zip_path = sys.argv[1], sys.argv[2]
with zipfile.ZipFile(zip_path, "w", compression=zipfile.ZIP_DEFLATED, compresslevel=9) as zf:
    for root, dirs, files in os.walk(out):
        dirs.sort()
        files.sort()
        for name in files:
            path = os.path.join(root, name)
            zf.write(path, os.path.relpath(path, out))
PY

echo "$OUT"
echo "$ZIP ($(du -h "$ZIP" | cut -f1))"
