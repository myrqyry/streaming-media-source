#!/usr/bin/env bash
# Fault-inject only the extractor subprocess, then exercise real libobs
# transport with the actual installed engine. No production config is touched.
set -euo pipefail
smoke=$(realpath "$1")
module=$(realpath "$2")
runtime=$(realpath "$3")
url=${4:-https://www.youtube.com/watch?v=jNQXAC9IVRw}
root=$(mktemp -d)
echo "Evidence: $root"
export SM_REAL_EXTRACTOR="$runtime/yt-dlp"
for mode in transient exhausted limited disabled; do
  work="$root/$mode"
  mkdir -p "$work/data/runtime" "$work/config"
  ln -s "$runtime/deno" "$work/data/runtime/deno"
  cat > "$work/data/runtime/yt-dlp" <<'EOF'
#!/bin/bash
base=$(dirname "$0")
printf 'attempt\n' >>"$base/attempts"
if [[ "$SM_FIXTURE_MODE" == transient && $(wc -l <"$base/attempts") -gt 1 ]]; then
  exec "$SM_REAL_EXTRACTOR" "$@"
fi
if [[ "$SM_FIXTURE_MODE" == limited ]]; then code=429; else code=503; fi
echo "ERROR: HTTP Error $code https://example.invalid/?token=PRIVATE_FIXTURE" >&2
exit 1
EOF
  chmod +x "$work/data/runtime/yt-dlp"
  expected="Media provider temporarily unavailable (503)"
  [[ "$mode" != limited ]] || expected="Media provider rate limited requests (429); retry later"
  [[ "$mode" != transient ]] || expected=""
  disabled=0; [[ "$mode" != disabled ]] || disabled=1
  timeout 90 xvfb-run -a env SM_FIXTURE_MODE="$mode" SMOKE_MODULE_DATA="$work/data" SMOKE_MODULE_CONFIG="$work/config" SMOKE_NO_RECOVERY="$disabled" SMOKE_EXPECT_ERROR="$expected" SMOKE_RESUME_ONLY=1 LIBGL_ALWAYS_SOFTWARE=1 LP_NUM_THREADS=2 "$smoke" "$module" "$url" >"$work/log" 2>&1
  count=1; [[ "$mode" != transient ]] || count=2; [[ "$mode" != exhausted ]] || count=3
  [[ $(wc -l <"$work/data/runtime/attempts") == "$count" ]]
  ! grep -q PRIVATE_FIXTURE "$work/log"
  echo "PASS $mode ($count extractor invocations)"
done
