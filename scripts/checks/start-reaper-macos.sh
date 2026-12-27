#!/usr/bin/env bash
# CI only: install REAPER on a throwaway Mac, add the given .dylib, and start it.
# Needs REAPER_VERSION and REACLAW_KEY.
set -euo pipefail

DYLIB="${1:?path to .dylib}"
RES="$HOME/Library/Application Support/REAPER"

if [ -z "${CI:-}" ]; then
    echo "error: this overwrites REAPER's settings; it is only for CI" >&2
    exit 1
fi

curl -fsSL "https://www.reaper.fm/files/7.x/reaper${REAPER_VERSION}_universal.dmg" -o /tmp/reaper.dmg
mkdir -p /tmp/reaper-dmg
# The image shows a license and waits for an answer.
yes 2>/dev/null | PAGER=cat hdiutil attach /tmp/reaper.dmg -nobrowse -readonly -mountpoint /tmp/reaper-dmg >/dev/null || true
cp -R /tmp/reaper-dmg/REAPER.app /Applications/
# On Intel, REAPER asks for an administrator password to install ReWire.
rm -rf /Applications/REAPER.app/Contents/Plugins/*ReWire*.bundle
hdiutil detach /tmp/reaper-dmg >/dev/null || true

mkdir -p "$RES/UserPlugins" "$RES/reaclaw"
cp "$DYLIB" "$RES/UserPlugins/reaper_reaclaw.dylib"
cat > "$RES/reaclaw/config.json" <<JSON
{
  "server":  { "host": "127.0.0.1", "port": 9091, "thread_pool_size": 2 },
  "tls":     { "enabled": true, "generate_if_missing": true, "cert_file": "", "key_file": "" },
  "auth":    { "type": "api_key", "key": "$REACLAW_KEY" },
  "logging": { "level": "info", "file": "/tmp/reaclaw_ci.log", "format": "text" }
}
JSON
# A recent "last version check" stops REAPER opening its update dialog, which
# would block the main thread.
printf '[verchk]\nlastt=%s\n' "$(date +%s)" > "$RES/reaper.ini"

nohup /Applications/REAPER.app/Contents/MacOS/REAPER -nosplash -newinst >/tmp/reaper_stdout.log 2>&1 &
