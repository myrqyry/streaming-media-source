#!/usr/bin/env bash
set -euo pipefail
root="$(cd "$(dirname "$0")/../.." && pwd)"
[[ "$MODULE" == obs-streaming-media && "$PUBLIC_NAME" == streaming-media-source ]]
engine="${OBS_CI_ENGINE_ROOT:?Missing verified shared engine}"
[[ "$(git -C "$engine" rev-parse HEAD)" == "${ENGINE_REVISION:?Missing engine revision}" ]]
export OBS_CI_SCRIPTS="$engine/scripts" PYTHONDONTWRITEBYTECODE=1
python "$root/.github/scripts/test-native-caller.py"
python "$root/.github/scripts/test-readme-links.py"
python "$root/.github/scripts/check_readme_links.py" "$root/README.md"
if [[ "$TARGET" == linux-x86_64 ]]; then
    exec python "$engine/scripts/standard_linux.py" "$root"
fi
exec python "$engine/scripts/native_caller.py" "$root"
