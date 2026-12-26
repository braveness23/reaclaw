#!/usr/bin/env bash
# Build a static OpenSSL for the release binaries. Single source of truth for
# the OpenSSL version we ship; CI caches the result keyed on this file's hash.
#
# usage: build-openssl.sh <linux-x86_64|linux-aarch64|mingw64> <install-prefix>
set -euo pipefail

OPENSSL_VERSION=3.5.10

TARGET="${1:?target}"
PREFIX="${2:?install prefix}"

ARGS=("$TARGET" "--prefix=$PREFIX" --libdir=lib no-shared no-tests no-apps no-docs)
case "$TARGET" in
    mingw64) ARGS+=(--cross-compile-prefix=x86_64-w64-mingw32-) ;;
    linux-*) ARGS+=(-fPIC) ;;
    *) echo "error: unsupported target $TARGET" >&2; exit 1 ;;
esac

WORK="$(mktemp -d)"
trap 'rm -rf "$WORK"' EXIT
NAME="openssl-$OPENSSL_VERSION"
URL="https://github.com/openssl/openssl/releases/download/$NAME/$NAME.tar.gz"
curl -fsSL "$URL" -o "$WORK/$NAME.tar.gz"
curl -fsSL "$URL.sha256" -o "$WORK/sum"
echo "$(awk '{print $1}' "$WORK/sum")  $WORK/$NAME.tar.gz" | sha256sum -c -
tar xzf "$WORK/$NAME.tar.gz" -C "$WORK"
cd "$WORK/$NAME"
./Configure "${ARGS[@]}"
make -j"$(nproc)" build_libs >/dev/null
make install_dev >/dev/null
