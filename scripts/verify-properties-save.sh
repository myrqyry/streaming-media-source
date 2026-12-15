#!/usr/bin/env bash
set -euo pipefail
repo="$(cd "$(dirname "$0")/.." && pwd)"
module="$(realpath "${1:-$repo/build/obs-streaming-media.so}")"
root=$(mktemp -d /tmp/sm-properties.XXXXXX)
echo "Evidence: $root"
cfg="$root/home/.config/obs-studio"
mkdir -p "$cfg/plugins/obs-streaming-media/bin/64bit" "$cfg/plugins/properties-save-probe/bin/64bit"
cp "$module" "$cfg/plugins/obs-streaming-media/bin/64bit/obs-streaming-media.so"
# Deliberately offline extractor fixture; bookmark/transport persistence is
# under test, not network access or successful media decoding.
runtime="$cfg/plugins/obs-streaming-media/data/runtime"
mkdir -p "$runtime"
printf '#!/bin/sh\necho "ERROR: HTTP Error 503" >&2\nexit 1\n' >"$runtime/yt-dlp"
printf '#!/bin/sh\nexit 1\n' >"$runtime/deno"
chmod +x "$runtime/yt-dlp" "$runtime/deno"

printf '[General]\nFirstRun=true\n' >"$cfg/user.ini"
g++ -std=c++17 -fPIC -shared "$repo/tests/properties-save-probe.cpp" -o "$cfg/plugins/properties-save-probe/bin/64bit/properties-save-probe.so" -I"$repo/src" $(pkg-config --cflags --libs Qt6Widgets) -I/usr/include/obs -lobs -lobs-frontend-api
timeout 45s xvfb-run -a -s '-screen 0 1600x1000x24' env HOME="$root/home" XDG_CONFIG_HOME="$root/home/.config" XDG_CACHE_HOME="$root/home/.cache" XDG_DATA_HOME="$root/home/.local/share" LIBGL_ALWAYS_SOFTWARE=1 LP_NUM_THREADS=2 /usr/bin/obs --multi --disable-shutdown-check --no-updater >"$root/obs.log" 2>&1
grep 'SM_PROP' "$root/obs.log"
grep -q 'SM_PROP done failures=0' "$root/obs.log"
