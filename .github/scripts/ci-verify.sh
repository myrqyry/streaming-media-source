#!/usr/bin/env bash
set -euo pipefail
fail(){ printf '%s\n' "$*" >&2; exit 2; }
root="$(cd "$(dirname "$0")/../.." && pwd)"
[[ "${MODULE:-}" == obs-streaming-media && "${PUBLIC_NAME:-}" == streaming-media-source ]] || fail 'Unsupported module'
case "${TARGET:-}" in linux-x86_64) ext=tar.gz;; windows-x64|macos-arm64|macos-x86_64) ext=zip;; *) fail 'Unsupported target';; esac
[[ "${OBS_VERSION:-}" == 32.2.0 || "${OBS_VERSION:-}" == 33.0.3 ]] || fail 'Unsupported OBS version'
[[ "${ARCHIVE:-}" == "$MODULE-$TARGET-obs$OBS_VERSION-test.$ext" ]] || fail 'Unexpected archive'
[[ "${MINIMUM_TESTS:-}" =~ ^[1-9][0-9]{1,4}$ && "$MINIMUM_TESTS" -ge 12 ]] || fail 'Minimum test floor is 12'
if [[ "$TARGET" != linux-x86_64 ]]; then
  [[ "${OBS_CI_NATIVE_MINIMUM_TESTS:-}" =~ ^[1-9][0-9]{1,4}$ && "$OBS_CI_NATIVE_MINIMUM_TESTS" -ge 11 ]] || fail 'Native test floor is 11'
fi
[[ "${OBS_CI_LINUX_SDK_CACHE:-false}" == false ]] || fail 'SDK caching is disabled until separately qualified'
pin="$(python - "$root/.github/workflows/ci.yml" <<'PY'
import re,sys
from pathlib import Path
text=Path(sys.argv[1]).read_text()
uses=re.findall(r'^\s+uses: myrqyry/obs-plugin-ci/\.github/workflows/build\.yml@([0-9a-f]{40})\s*$',text,re.M)
engine=re.findall(r'^\s+engine-revision: ([0-9a-f]{40})\s*$',text,re.M)
if len(uses)!=1 or uses!=engine:raise SystemExit('Shared engine pins disagree')
print(engine[0])
PY
)"
[[ "${ENGINE_REVISION:-}" == "$pin" ]] || fail 'Unexpected engine revision'
if [[ "${GITHUB_ACTIONS:-}" == true && ( -n "${OBS_CI_LOCAL_SDK:-}" || -n "${STREAMING_LOCAL_SDK:-}" ) ]]; then fail 'Local SDK forbidden on hosted runners'; fi
[[ -z "${STREAMING_LOCAL_SDK:-}" ]] || fail 'Use OBS_CI_LOCAL_SDK for local qualification'
engine="${OBS_CI_ENGINE_ROOT:-}"
[[ -n "$engine" && -d "$engine" ]] || fail 'Missing engine checkout'
[[ "$(git -C "$engine" rev-parse HEAD)" == "$pin" ]] || fail 'Unexpected engine revision'
export OBS_CI_SCRIPTS="$engine/scripts" PYTHONDONTWRITEBYTECODE=1
# Preserve the actual calling shell for child-process contract tests. Windows
# PATH may also expose WSL bash, which cannot run the Git Bash fixture paths.
if [[ "${OSTYPE:-}" == msys* || "${OSTYPE:-}" == cygwin* ]]; then
  export STREAMING_CI_BASH="$(cygpath -w "$BASH")"
else
  export STREAMING_CI_BASH="$BASH"
fi
python "$root/.github/scripts/test-ci-adapter.py"
python "$root/.github/scripts/test-native-caller.py"
python "$root/.github/scripts/test-source-export.py"
python "$root/.github/scripts/test-readme-links.py"
python "$root/.github/scripts/check_readme_links.py" "$root/README.md"
if [[ "$TARGET" == linux-x86_64 ]]; then
    if [[ -n "${OBS_CI_LOCAL_SDK:-}" ]]; then
      [[ "$(cat "$OBS_CI_LOCAL_SDK/OBS_SDK_VERSION")" == "$OBS_VERSION" ]] || fail 'Unexpected local SDK version'
    fi
    exec python "$engine/scripts/standard_linux.py" "$root"
fi
exec python "$engine/scripts/native_caller.py" "$root"
