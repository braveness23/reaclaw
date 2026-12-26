#!/usr/bin/env bash
# Fail if a release .so would not load on the oldest distros we support:
# it must not need a system OpenSSL, or a glibc newer than MAX_GLIBC.
set -euo pipefail

MAX_GLIBC=2.28
SO="${1:?path to .so}"

if readelf -d "$SO" | grep -E 'NEEDED.*lib(ssl|crypto)'; then
    echo "error: $SO links a system OpenSSL; it must be static" >&2
    exit 1
fi
NEWEST="$(readelf -V "$SO" | grep -oE 'GLIBC_[0-9.]+' | sed 's/GLIBC_//' | sort -Vu | tail -1)"
if [ "$(printf '%s\n' "$NEWEST" "$MAX_GLIBC" | sort -V | tail -1)" != "$MAX_GLIBC" ]; then
    echo "error: $SO needs glibc $NEWEST, newer than $MAX_GLIBC" >&2
    exit 1
fi
# Captured first: grep -q exits early, and under pipefail readelf's SIGPIPE
# would read as "no match".
DEFINED="$(readelf --dyn-syms -W "$SO" | awk '$7 != "UND" {print $8}')"
if ! grep -qx 'ReaperPluginEntry' <<<"$DEFINED"; then
    echo "error: $SO does not export ReaperPluginEntry" >&2
    exit 1
fi
if grep -qE '^SSL_(new|read|CTX_new)(@|$)' <<<"$DEFINED"; then
    echo "error: $SO exports its OpenSSL symbols, which can clash with other plugins" >&2
    exit 1
fi
echo "ok: $SO needs glibc $NEWEST, OpenSSL is static and hidden"
