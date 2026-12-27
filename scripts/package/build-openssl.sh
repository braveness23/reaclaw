#!/usr/bin/env bash
# Build a static OpenSSL for the release binaries. Single source of truth for
# the OpenSSL version we ship; CI caches the result keyed on this file's hash.
#
# usage: build-openssl.sh <linux-x86_64|linux-aarch64|mingw64|macos-universal> <install-prefix>
set -euo pipefail

OPENSSL_VERSION=3.5.10

TARGET="${1:?target}"
PREFIX="${2:?install prefix}"

# macOS: build each architecture, then merge the two pairs of libraries.
if [ "$TARGET" = macos-universal ]; then
    PARTS="$(mktemp -d)"
    trap 'rm -rf "$PARTS"' EXIT
    for arch in arm64 x86_64; do
        "$0" "darwin64-$arch-cc" "$PARTS/$arch"
    done
    mkdir -p "$PREFIX"
    cp -R "$PARTS/arm64/." "$PREFIX/"
    for lib in libssl.a libcrypto.a; do
        lipo -create "$PARTS/arm64/lib/$lib" "$PARTS/x86_64/lib/$lib" -output "$PREFIX/lib/$lib"
    done
    exit 0
fi

ARGS=("$TARGET" "--prefix=$PREFIX" --libdir=lib no-shared no-tests no-apps no-docs)
case "$TARGET" in
    mingw64) ARGS+=(--cross-compile-prefix=x86_64-w64-mingw32-) ;;
    linux-*) ARGS+=(-fPIC) ;;
    darwin64-*) ARGS+=(-mmacosx-version-min=10.15) ;;
    *) echo "error: unsupported target $TARGET" >&2; exit 1 ;;
esac

WORK="$(mktemp -d)"
trap 'rm -rf "$WORK"' EXIT
NAME="openssl-$OPENSSL_VERSION"
URL="https://github.com/openssl/openssl/releases/download/$NAME/$NAME.tar.gz"
curl -fsSL "$URL" -o "$WORK/$NAME.tar.gz"
curl -fsSL "$URL.sha256" -o "$WORK/sum"
echo "$(awk '{print $1}' "$WORK/sum")  $WORK/$NAME.tar.gz" | shasum -a 256 -c -
tar xzf "$WORK/$NAME.tar.gz" -C "$WORK"
cd "$WORK/$NAME"
./Configure "${ARGS[@]}"
make -j"$(getconf _NPROCESSORS_ONLN)" build_libs >/dev/null
make install_dev >/dev/null
