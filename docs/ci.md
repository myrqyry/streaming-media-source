# Shared CI qualification candidate

The OBS 32/33 eight-target matrix pins shared engine `d03a43a` (full revision `d03a43aa4a574b2ddd35f0e57e7946f7794780c9`). Release audit and draft workflows use the same pin. It owns
SDK acquisition, native build, named CTests, architecture checks, staging
and archive readback. Streaming Media Source owns its exact WebSocket
header pins, four required license notices and Linux image-runtime test.
Linux uses Release and 12 required tests; native uses RelWithDebInfo and
11 required tests, with the original 60/90-second per-test timeouts.
No bundled yt-dlp/Deno executables or automatic releases. Existing
Linux-only live playback harness remains separate. The completed ten-item
enhancement candidate has passed a clean Linux Release build with the
optional Core module (18/18 CTests), pinned shared-engine adapter contracts,
exact source export, module-only shared caller staging, and separate local
bundled/system-runtime package checks. The staged bundled module using
verified Deno 2.9.9 and yt-dlp 2026.11.23 passed native Twitch indexed VOD
playback, dock and external pause/resume, seek, audio and teardown.
The existing minimum test floors are unchanged; this local result is not
the hosted OBS 32/33 eight-target matrix or a binary redistribution review.
The cited ten-item candidate is a historical local qualification. The current local queue/bookmark fixes have separate regression evidence below; neither local result establishes a fresh hosted matrix pass.

Local qualification from this checkout: build the pinned shared engine
and use a fresh runner directory with `OBS_CI_ENGINE_ROOT`, `ENGINE_REVISION`,
`MODULE=obs-streaming-media`, `PUBLIC_NAME=streaming-media-source`, `TARGET`,
`OBS_VERSION`, `ARCHIVE` and `MINIMUM_TESTS` set to the matrix values; invoke
`bash .github/scripts/ci-verify.sh`. `OBS_CI_LOCAL_SDK` is an explicit local
Linux-only override; use the actual pinned SDK, never relabel another SDK.
Native hosts set `OBS_CI_NATIVE_MINIMUM_TESTS=11`.

## Local regression checkpoint — 2026-12-20

The configured Linux build with Core enabled passed 22/22 CTests, including
concurrent Streaming Audio updates, queue-only no-reresolve behavior, module
unload with a live source, WebSocket registration teardown and native GIF
admission/timing checks. All 11 isolated native Properties checks passed.
ASan/UBSan passed the audio update, module lifetime and native image tests.
TSan could not initialize in this environment (`unexpected memory mapping`),
so no thread-sanitizer clearance is claimed.

The module-lifetime regression failed against the old Core application reset
and passed with process-lifetime Qt ownership. Real isolated YouTube audio
playback passed with 41 source-audio and 43 mixed-audio blocks plus
pause/seek/resume. A fresh audio record/restore cycle also passed:
`RESTART_RECORD ... pos=3181 bookmark=3157 ok=1` and
`RESTART_PLAYING expected=3157 pos=4133 playback=1 queue=1 ok=1`.
These are Linux OBS 32 results, not a fresh hosted OBS 32/33 matrix,
Windows WIC execution test, production installation or user OBS restart.

## Local regression checkpoint — 2026-12-15

At source revision `606847e`, the configured Linux Release build
(with `STREAMING_MEDIA_BUILD_CORE=ON`, local libobs SDK metadata 32.0.1)
passed 19/19 CTests, zero failures or skips, in 13.56 seconds.
Both native modules built. The isolated OBS Properties probe passed all
11 checks using the offline extractor failure fixture, including genuine
edit confirmation and private bookmark restoration. This does not
requalify network playback or seeking after restoring a bookmark.

    cmake --build build --parallel 2
    ctest --test-dir build --output-on-failure --no-tests=error
    bash scripts/verify-properties-save.sh "$PWD/build/obs-streaming-media.so"

The 12/11 shared minimum test floors are not the full configured
inventory. The optional Linux Core test and display-dependent image
test depend on the configuration and available tools. The hosted
eight-target result at 0431678 remains a separate checkpoint.

---

The two branch-only pilot workflows are superseded by this full matrix. Their original revisions and run evidence remain in Git history. The fail-closed adapter checks and exact notice, directory symlink, and source-notice regressions are retained in the shared caller tests.

Historical qualification record follows. References to the retired
caller-specific SDK/verifier scripts below describe the old implementation,
not current reproduction commands.

# CI and package verification

The initial Linux CI pilot adapts the pinned OBS SDK build from Framerot
(commit 16d1ece8), the strict test gate and version-specific build approach
from Timeline, and the package/content integrity checks from both.
The two pilot repositories carry self-contained copies so neither needs
access to another private repository at build time. Promote a shared,
versioned workflow only after the pilots qualify.

## Verification stages

1. Check common relative Markdown links and HTML image sources in README.
   These checks do not validate remote URLs or heading anchors.
2. Download the selected pinned OBS source and verify its pinned SHA-256 before
   building and installing the SDK into runner-local storage.
3. Configure a clean Release build with explicit SDK CMake package paths.
4. Require the native CTest suite to register at least the baseline number
   of tests and pass under Xvfb/software rendering without skipped tests.
5. Stage the module via CMake install, enforce the exact native module and project license notice
   payload, reject embedded runtime search paths, and check shared libraries.
6. Create a temporary archive, verify its SHA-256, extract it separately,
   and compare the extracted module to the staged module.

The workflow runs on pull requests, pushes to main/master and the qualification branches, and manual
dispatch. It has read-only repository permissions and no automatic
release. Verified module-only test archives and their SHA-256 checksums are uploaded with 14-day retention after all build/test/package gates pass. The checksum is recorded in the run summary.
A passing job establishes the tested Linux SDK/build/package path, not
interactive OBS behavior, GPU-driver coverage, or cross-platform support.
No user OBS profile is modified by the verifier.

## Reproduce on a developer machine

Run from the project root with build dependencies installed. For the
exact CI SDK, use an empty temporary directory and run:

    bash .github/scripts/prepare-obs32-sdk.sh /tmp/plugin-obs32-sdk

Then run the project-specific verifier (see the workflow for the module
name and baseline test count) against /tmp/plugin-obs32-sdk/sdk and a
new empty work directory. The verifier requires an SDK prepared with the version marker
`OBS_SDK_VERSION`; do not relabel an unrelated installed SDK.
Keep the live OBS application and profile separate from build staging.

## Local qualification — 2026-11-24

The pinned OBS 32.2.0 SDK was downloaded, checksum-verified and built
from source. A clean Release build of the committed source plus this
CI change passed all 9 CTest cases, the module-only package allowlist,
shared-library checks, SHA-256 verification and extraction comparison.
The first [GitHub-hosted run](https://github.com/myrqyry/streaming-media-source/actions/runs/45404314210)
was marked failed before any steps ran because of the Actions budget.
After the repository became public, [attempt 2 of the later run](https://github.com/myrqyry/streaming-media-source/actions/runs/45412791743)
completed successfully. This qualifies the existing Linux SDK/build/test
workflow, not Windows, macOS or the live playback paths.

The temporary archives are intentionally not release packages. Public
redistribution requires the owner to establish licensing, provenance and
platform qualification first. Never publish local logs, scenes, models,
private development notes, or third-party executables by default.

## Windows and macOS qualification

The native qualification matrix adds Windows x64 (Visual Studio 2026),
macOS Apple Silicon and macOS Intel (Xcode) to the existing Linux job.
It uses the selected checksum-pinned OBS source archive and WebSocket
API header; OBS's own dependency bootstrap verifies the matching Qt and
obs-deps archives specified in its CMakePresets.json.

Run on a matching native host with Python 3.12+, CMake and the appropriate
compiler and SDK installed:

    python .github/scripts/verify-native.py <new-empty-work-directory>

The job builds the OBS development SDK, builds the plugin and runs all
configured deterministic regression executables. Updater asset-selection
fixtures cover all three supported platform assets. Filesystem activation
and rollback tests run on supported native hosts; the actual upstream
update and rollback through the dock have been qualified on Linux only. The live YouTube/X11
harness remains Linux-only.

Windows stages a per-plugin folder with bin/64bit/obs-streaming-media.dll
and data/licenses. macOS stages obs-streaming-media.plugin with the native
Mach-O binary, bundle metadata and license resources. The jobs validate
architecture, installed contents, archive integrity and SHA-256. macOS
uses an ad-hoc signature for test purposes, not Developer ID notarization.
No yt-dlp or Deno executables, runtime dependency DLLs, or third-party
frameworks are copied into these packages.

The OBS 32.2.0 baseline passed all four hosted jobs in [run 45528453220](https://github.com/myrqyry/streaming-media-source/actions/runs/45528453220). The later merged video/audio baseline passed all eight OBS 32/33 matrix jobs in [run 45542976014](https://github.com/myrqyry/streaming-media-source/actions/runs/45542976014). TikTok-specific changes remain outside that hosted qualification.
CI test archives are eligible for artifact upload; no release binaries are published. Actual OBS
load, playback, audio, playlist imports, and clean teardown on the target
platforms remain necessary before claiming production support.

### OBS 32.2.0 SDK compatibility corrections

The first native qualification run (45511857181) passed Linux but exposed
two upstream SDK defects. MSVC rejects the boolean list getter's read of
the double union member (C4244/C2220); the getter must read the boolean
member used by the corresponding insertion functions. Both Mac runners
built libobs but failed to resolve the generated framework-relative
imported target. The native verifier applies one exact, checked source
replacement for each affected platform after verifying the upstream
archive checksum. macOS CMake package exports move to lib/cmake while
frameworks and headers stay in their normal locations. The patches fail
closed if the original source text changes. They affect only the
temporary SDK build, not the user's OBS installation or our plugin.

The second qualification pass (PR run 45512874672, commit 72af0c8)
successfully built the Windows SDK and compiled and ran all nine tests
on both Mac architectures. Windows stopped at dependency-directory
selection: upstream also provisions x86 helper dependencies. The verifier
now selects the exact pinned x64 pair and rejects a missing required
directory. macOS installation succeeded but the lipo invocation had
the input file after -verify_arch; the input now precedes the operation.
The deployment target is macOS 13.0 to match the linked Qt framework
minimum reported by the linker. Regression tests reproduce both
verifier defects. Native package qualification still requires a green
rerun; live playback remains a separate gate.

### Windows headless Qt platform

PR run [45514383898](https://github.com/myrqyry/streaming-media-source/actions/runs/45514383898)
at 1f1f7c8 passed Linux and both Mac native build/test/archive jobs.
Windows compiled successfully and passed eight of nine tests; the
dock-theme-test timed out with no diagnostic output. Inspection of the
central directory of the exact pinned Windows Qt dependency asset
(windows-deps-qt6-2026-07-15-x64.zip) found qminimal.dll, qwindows.dll
and qdirect2d.dll, but no qoffscreen.dll. The test had forced offscreen
on every platform. Windows now uses minimal and the verifier checks its
DLL exists before launching CTest; Linux and macOS retain offscreen.
The test emits startup/platform/teardown diagnostics to stderr.
The narrow-layout test assigns the dock width explicitly, verifying
a preview no wider than 80 pixels at a 240-pixel dock width rather than
depending on top-level window manager sizing or default fonts.
The same assertions pass locally with both Qt backends. All nine Linux
tests and four Python verifier tests passed. Hosted Windows qualification
requires a successful rerun. The pinned Mac universal dependency choice
is tested for both architectures; OBS/Qt dependencies are explicitly
unpacked by role.

## OBS 32 and 33 compatibility

The [shared SDK pin file](https://github.com/myrqyry/obs-plugin-ci/blob/d03a43aa4a574b2ddd35f0e57e7946f7794780c9/scripts/obs-sdk-pins.json) at the caller's recorded engine revision and [hosted source pin receipt](../third-party/hosted-source-pins.json)
record source digests, the obs-websocket revision/header and the dependency release.
On a pin change, verify the live caller revision rather than reusing this historical receipt.

| Version | Linux runner | Native dependency release | Windows / Linux layout |
| --- | --- | --- | --- |
| 32.2.0 | Ubuntu 24.04 | 2026-07-15 | Legacy `bin/64bit/` |
| 33.0.3 | Ubuntu 26.04 | 2026-10-23 | Module at plugin directory root |

Both versions use the Visual Studio 2026 x64 runner and native Xcode
runners for Apple Silicon and Intel. Mac packages remain plugin bundles.
OBS 33 Linux requires FFmpeg 8 or newer. Use a matching isolated build
environment; the developer's Linux Mint Qt 6.4 / FFmpeg 6 libraries are
not an OBS 33 SDK.

Linux reproduction, with the matching runner's dependencies installed:

```sh
bash .github/scripts/prepare-obs32-sdk.sh /tmp/plugin-obs33-sdk 33.0.3
bash .github/scripts/verify-linux.sh /tmp/plugin-obs33-sdk/sdk /tmp/plugin-obs33-ci obs-streaming-media 9
```

The preparation script retains its historical filename and defaults to
32.2.0 when no version is supplied. Native Windows/macOS reproduction:

```sh
python .github/scripts/verify-native.py /path/to/new-work-directory --obs-version 33.0.3
```

The OBS 32 Windows boolean-property correction is already present
upstream in 33.0.3. The verifier checks that corrected source instead
of applying the old patch. The exact macOS framework export correction
remains applicable. Both were checked against the actual OBS 33 archive.

CMake supports `STREAMING_MEDIA_PACKAGE_LAYOUT=auto|legacy|modern`.
Automatic selection uses the detected libobs version; CI selects the
expected layout explicitly and checks staged paths. The Linux OBS 33
per-user install root is `$XDG_DATA_HOME/obs-studio/plugins`, defaulting
to `~/.local/share/obs-studio/plugins`. Windows uses
`%ProgramData%/obs-studio/plugins`. Preserve the stable module/source
identity and never keep duplicate legacy and modern installations.

The OBS 33 archive/header hashes and exact upstream patch targets were
verified locally; the seven Python verifier tests and all nine C++
regressions passed with the pinned OBS 32 SDK. Both legacy and modern
package layouts were staged with identical module bytes using that SDK.
That validates packaging, not OBS 33 binary compatibility. The subsequent merged video/audio baseline passed actual native builds, deterministic tests and packaging across the complete OBS 32/33 matrix ([run 45542976014](https://github.com/myrqyry/streaming-media-source/actions/runs/45542976014)). Actual OBS 33 playback and the newer TikTok matrix remain unqualified.
The full matrix covers eight jobs. The reusable workflow uploads exactly one verified module-only test archive plus SHA256SUMS per job; hosted artifact upload on this new branch remains to be qualified. No release is created.

### Public artifact names

Downloadable test artifacts and their enclosed archives use
`streaming-media-source-<platform>-obs<version>-test` (archive suffix
.tar.gz or .zip). The installed module and its existing directories retain
`obs-streaming-media` to preserve compatible upgrades. The original shared
CI run 45558327793 passed all eight jobs and uploaded eight artifacts;
the public-name workflow revision passed the eight-job matrix and uploaded
eight correctly named archives in [run 45566510651](https://github.com/myrqyry/streaming-media-source/actions/runs/45566510651).
The reconciled resume-controls baseline raises the required CTest minimum to 10;
its new hosted matrix remains to be verified.

### Native test count correction

The reconciled [run 45914645113](https://github.com/myrqyry/streaming-media-source/actions/runs/45914645113)
compiled and passed all ten regressions across eight OBS 32/33 jobs. Both
Linux archives were uploaded, but six Windows/macOS jobs stopped before
packaging because the native verifier still required exactly nine tests.
The native verifier now honors the shared `MINIMUM_TESTS` environment
value (or explicit `--minimum-tests`), defaulting to 10 for direct runs.
It permits additional passing cases but rejects incomplete or skipped,
failed, or errored reports. Full hosted packaging requires a new run.

## Corresponding source candidates

The shared qualification workflow creates a separate source archive on Linux OBS 32.2.0, with the matching native package payload manifest. The archive is exported from the exact clean committed tree, not the working directory. Agent guidance and workspace continuity files are excluded; build/install scripts, source, tests and notices remain. The export contract checks file inventory, executable modes and exact Git blob contents. No bundled runtime executables or automatic publication. Redistribution review remains required.

Use the manually dispatched **Audit release candidate** action to verify the exact successful workflow run and source revision. **Prepare release draft** is an explicit redistribution-reviewed draft-only action. The version must match the project's metadata; publication remains separate.
