#!/usr/bin/env bash
# Fail if a release .dylib would not load on the Macs we support: it must hold
# both architectures, need only system libraries, and export only our entry point.
set -euo pipefail

DYLIB="${1:?path to .dylib}"

for arch in arm64 x86_64; do
    lipo "$DYLIB" -verify_arch "$arch" || { echo "error: $DYLIB has no $arch code" >&2; exit 1; }

    # The first line names the file and the next one is the library's own id.
    FOREIGN="$(otool -arch "$arch" -L "$DYLIB" | tail -n +3 | awk '{print $1}' | grep -vE '^(/usr/lib/|/System/Library/)' || true)"
    if [ -n "$FOREIGN" ]; then
        echo "error: $DYLIB ($arch) needs non-system libraries: $FOREIGN" >&2
        exit 1
    fi

    EXPORTS="$(nm -arch "$arch" -gUj "$DYLIB" | grep . || true)"
    if [ "$EXPORTS" != "_ReaperPluginEntry" ]; then
        echo "error: $DYLIB ($arch) must export only ReaperPluginEntry, but exports:" >&2
        head -20 <<<"$EXPORTS" >&2
        exit 1
    fi
done
codesign --verify --strict "$DYLIB"

MINOS="$(vtool -arch x86_64 -show-build "$DYLIB" | awk '$1 == "minos" || $1 == "version" {print $2; exit}')"
if [ "$MINOS" != 10.15 ]; then
    echo "error: $DYLIB needs macOS $MINOS on Intel, expected 10.15" >&2
    exit 1
fi
echo "ok: $DYLIB is universal, needs macOS $MINOS or later and only system libraries"
