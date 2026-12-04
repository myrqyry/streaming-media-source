#!/usr/bin/env bash
# Narrow pilot: use the restored shared engine but preserve the native SDK and verifier.
set -euo pipefail
fail(){ printf '%s\n' "$*" >&2; exit 2; }
root="$(cd "$(dirname "$0")/../.." && pwd)"
[[ "${MODULE:-}" == obs-streaming-media && "${PUBLIC_NAME:-}" == streaming-media-source ]] || fail "Unsupported pilot module"
[[ "${TARGET:-}" == linux-x86_64 && "${OBS_VERSION:-}" == 32.2.0 ]] || fail "Unsupported pilot target"
[[ "${ARCHIVE:-}" == obs-streaming-media-linux-x86_64-obs32.2.0-test.tar.gz ]] || fail "Unexpected archive"
[[ "${MINIMUM_TESTS:-}" =~ ^(1[0-9]|[2-9][0-9]|[1-9][0-9]{2,5})$ ]] || fail "Minimum test floor must be at least 10"
[[ "${OBS_CI_LINUX_SDK_CACHE:-false}" == false ]] || fail "SDK caching is disabled in this pilot"
pin=82f5fd2fd93769d415d9450017ffea1ada2a7486
[[ "${ENGINE_REVISION:-}" == "$pin" ]] || fail "Unexpected engine revision"
if [[ "${GITHUB_ACTIONS:-}" == true && -n "${STREAMING_LOCAL_SDK:-}" ]]; then
    fail "Local SDK forbidden on hosted runners"
fi
engine="${OBS_CI_ENGINE_ROOT:-}"
[[ -n "$engine" && -d "$engine" ]] || fail "Missing engine checkout"
[[ "$(git -C "$engine" rev-parse HEAD)" == "$pin" ]] || fail "Unexpected engine revision"
binary="$engine/target/release/obs-ci"
[[ -f "$binary" && -x "$binary" && ! -L "$binary" ]] || fail "Missing restored engine executable"
"$binary" capabilities --require catalog-v1,inspect-module-v1,archive-audit-v1
export PYTHONDONTWRITEBYTECODE=1
python3 "$root/.github/scripts/test-verify-native.py"
python3 "$root/.github/scripts/test-ci-adapter.py"
[[ -d "${RUNNER_TEMP:?}" && ! -e "$RUNNER_TEMP/plugin-ci" ]] || fail "Expected fresh runner work directory"
sdk="${STREAMING_LOCAL_SDK:-$RUNNER_TEMP/obs-sdk/sdk}"
if [[ -z "${STREAMING_LOCAL_SDK:-}" ]]; then
    bash "$root/.github/scripts/prepare-obs32-sdk.sh" "$RUNNER_TEMP/obs-sdk" "$OBS_VERSION"
else
    echo "Local SDK only: $sdk (not hosted SDK or cache qualification)"
fi
[[ "$(cat "$sdk/OBS_SDK_VERSION")" == "$OBS_VERSION" ]] || fail "Unexpected SDK version"
bash "$root/.github/scripts/verify-linux.sh" "$sdk" "$RUNNER_TEMP/plugin-ci" "$MODULE" "$MINIMUM_TESTS"
"$binary" inspect-module "$RUNNER_TEMP/plugin-ci/$ARCHIVE" --module "$MODULE" --target "$TARGET" --obs-version "$OBS_VERSION"
