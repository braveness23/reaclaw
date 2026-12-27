#!/usr/bin/env bash
# Shared configure+build — used by CI (build-linux job) and the local
# pre-push hook (.githooks/pre-push), so a build that passes locally passes
# in CI. Edit compiler flags / CMake args here, never in the workflow.
set -euo pipefail

REPO_ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")/../.." && pwd)"
cd "$REPO_ROOT"

if [ ! -f vendor/httplib.h ]; then
    echo "error: vendor/ deps missing — run scripts/fetch-vendor-deps.sh first" >&2
    exit 1
fi

CMAKE_ARGS=(-B build -DCMAKE_BUILD_TYPE=Release)

# Release builds: link the static OpenSSL from scripts/package/build-openssl.sh
# so the extension doesn't depend on the user's distro having OpenSSL 3.
if [ -n "${REACLAW_STATIC_OPENSSL:-}" ]; then
    CMAKE_ARGS+=(-DOPENSSL_ROOT_DIR="$REACLAW_STATIC_OPENSSL" -DOPENSSL_USE_STATIC_LIBS=ON)
fi

# macOS release builds are universal: one .dylib for Intel and Apple Silicon.
if [ "$(uname)" = Darwin ] && [ -n "${REACLAW_STATIC_OPENSSL:-}" ]; then
    CMAKE_ARGS+=("-DCMAKE_OSX_ARCHITECTURES=arm64;x86_64" -DCMAKE_OSX_DEPLOYMENT_TARGET=10.15)
fi

# Transparent speedup, local or CI: if ccache is on PATH, use it. CI's runner
# image has it baked in; locally it's opt-in (apt/brew install ccache).
if command -v ccache >/dev/null 2>&1; then
    CMAKE_ARGS+=(-DCMAKE_C_COMPILER_LAUNCHER=ccache -DCMAKE_CXX_COMPILER_LAUNCHER=ccache)
fi

cmake "${CMAKE_ARGS[@]}"
cmake --build build --config Release -j"$(getconf _NPROCESSORS_ONLN)"
