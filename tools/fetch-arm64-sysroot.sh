#!/bin/sh
# Build a minimal arm64 Linux sysroot with SDL2 and SDL2_ttf development files
# for the zig cross build (make arm64).
#
# Usage: tools/fetch-arm64-sysroot.sh [SYSROOT]
# Default SYSROOT: <repo>/.sysroot-arm64 (ignored by git); or JOEY_ARM64_SYSROOT.
# Env: JOEY_ARM64_MIRROR (default http://ports.ubuntu.com/ubuntu-ports)
#
# The packages are Ubuntu 24.04 (noble) arm64, pinned by SHA-256 below. zig
# supplies the compiler and glibc itself; this sysroot only provides
# SDL2/SDL2_ttf headers, link libraries and pkg-config files. The default zig
# target is aarch64-linux-gnu.2.39 to match Ubuntu 24.04's glibc.
set -eu

ROOT=$(CDPATH= cd -- "$(dirname -- "$0")/.." && pwd)
SYSROOT=${1:-"${JOEY_ARM64_SYSROOT:-$ROOT/.sysroot-arm64}"}
BASE=${JOEY_ARM64_MIRROR:-http://ports.ubuntu.com/ubuntu-ports}
case "$SYSROOT" in
  ""|"/") echo "error: refusing to use '$SYSROOT' as sysroot" >&2; exit 2 ;;
esac

# Runtime + dev packages for SDL2/SDL2_ttf, plus the dev packages whose .pc
# files SDL2_ttf.pc requires (harfbuzz -> freetype2, glib, graphite2;
# freetype2 -> zlib, libpng, brotli; glib -> pcre2).
# Format: "<sha256> <relative path under the Ubuntu ports archive>".
PACKAGES="
9049decef2672534a714ad92713844282dfdb15722f5c760e6a204048c28e4b7 pool/main/b/brotli/libbrotli-dev_1.1.0-2build2_arm64.deb
84f67a7f615a40241a021d2b5948262e4b1fe6eb261de92314e8b1c04113aaf3 pool/main/f/freetype/libfreetype-dev_2.13.2+dfsg-1build3_arm64.deb
232ce9efbecefbf80f464ae352f89f3b75f867ff6bfc38ea834b1ade9a50b580 pool/main/g/glib2.0/libglib2.0-dev_2.80.0-6ubuntu1_arm64.deb
9920a506c1a4c870e10c8e23e3552186f97cda291d6295eccf98fbe080dd8c7a pool/main/g/graphite2/libgraphite2-dev_1.3.14-2build1_arm64.deb
2897a334893c407502f3787fb1ca10ddfd2e35c05a19637396afcfd55873db8d pool/main/h/harfbuzz/libharfbuzz-dev_8.3.0-2build2_arm64.deb
e79fd5827b83a713236a6c99b94496276cdce8e2dc01d66e67b2a43ed9862b01 pool/main/p/pcre2/libpcre2-dev_10.42-4ubuntu2_arm64.deb
7dc3a86050310ef00d7d631ee8072f92c6a9f8c1f523fbb0e71ea39dec7c5bac pool/main/libp/libpng1.6/libpng-dev_1.6.43-5build1_arm64.deb
75a42195b601d81f276faf4e88eeade9e1b88f13e4b71d4e1bdf614bc9d17ef5 pool/main/libs/libsdl2/libsdl2-2.0-0_2.30.0+dfsg-1build3_arm64.deb
72a3d34025c3ddf1abc6f17bb546cea245b23db6fdb08e51e904a6e0be206cdf pool/universe/libs/libsdl2/libsdl2-dev_2.30.0+dfsg-1build3_arm64.deb
7a23ed32398355c4e771a8a1eae344f3cbbaca6deffe4172f8ce900dd4154687 pool/universe/libs/libsdl2-ttf/libsdl2-ttf-2.0-0_2.22.0+dfsg-1_arm64.deb
e6a9ddf95bbb39bd55f9587fc874291d00cc8a5723b6d5a721bc50d646565926 pool/universe/libs/libsdl2-ttf/libsdl2-ttf-dev_2.22.0+dfsg-1_arm64.deb
3ca97d064a8f3dbe3fed05b6132ba0890237d26fae16060c1fb8ea22c2a846e9 pool/main/z/zlib/zlib1g-dev_1.3.dfsg-3.1ubuntu2_arm64.deb
"

TMP=$(mktemp -d "${TMPDIR:-/tmp}/joey-arm64-debs.XXXXXX")
trap 'rm -rf "$TMP"' EXIT

rm -rf "$SYSROOT"
mkdir -p "$SYSROOT"
while IFS=' ' read -r sum rel; do
  [ -n "$rel" ] || continue
  name=${rel##*/}
  echo "fetch $name"
  curl -fsSL "$BASE/$rel" -o "$TMP/$name"
  echo "$sum  $TMP/$name" | sha256sum -c - >/dev/null
  dpkg-deb -x "$TMP/$name" "$SYSROOT"
done <<EOF
$PACKAGES
EOF

# Only headers, libraries and pkg-config files are needed (doc/man pages are
# most of the extracted size).
rm -rf "$SYSROOT/usr/share/doc" "$SYSROOT/usr/share/man" "$SYSROOT/usr/share/lintian"

for f in \
  usr/lib/aarch64-linux-gnu/pkgconfig/sdl2.pc \
  usr/lib/aarch64-linux-gnu/pkgconfig/SDL2_ttf.pc \
  usr/include/SDL2/SDL.h \
  usr/include/aarch64-linux-gnu/SDL2/_real_SDL_config.h \
  usr/lib/aarch64-linux-gnu/libSDL2.so \
  usr/lib/aarch64-linux-gnu/libSDL2_ttf.so; do
  [ -e "$SYSROOT/$f" ] || { echo "error: sysroot missing $f" >&2; exit 1; }
done

echo "arm64 sysroot ready: $SYSROOT"
