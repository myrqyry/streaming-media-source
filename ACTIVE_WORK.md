# 2026-12-20 — Native source, image and teardown lifecycle

Branch context: master moved to 8c665fd during this slice, committing the dock
callback/shutdown fix. Current working tree adds the remaining lifecycle
hardening below and preserves the unrelated Python cache. No committed work is
being reported as dirty implementation.

RED: the Core module-lifetime regression destroyed QCoreApplication while a
source remained alive and failed after normal source release; the initial
force-shutdown variant also exposed libobs's separate private-child force-free
ordering and was narrowed to explicit module unload plus normal source
teardown. Real audio record/restore then exposed a second defect: patch updates
without defaults reset speed/buffer and triggered a fresh resolve, leaving
position zero. GIF admission initially rejected a valid fixture because an
absent local color table was mishandled; the parser was corrected, not the test.
GREEN: audio settings and private bookmark loads coalesce onto the source tick,
merge stored settings and preserve absent defaults. Queue-only edits no longer
re-resolve. Core's self-created Qt application has process lifetime and each
source holds its playlist server. WebSocket requests unregister, dock teardown
is idempotent and modal return is guarded. GIF cache budget is checked before
native decode; animation preserves 200ms ticks with bounded catch-up, CPU-only
image cleanup enters graphics, WIC workers initialize COM, and RGBA16F reports
scRGB.

Verification on the final tree: full native/Core build and 22/22 CTest passed;
11/11 isolated native Properties checks passed. ASan/UBSan passed audio update,
module lifetime and native image tests. TSan remains unavailable due its
runtime unexpected-memory-mapping failure, not a test-proven race clearance.
Real isolated YouTube audio smoke passed 41 source and 43 mixed audio blocks,
pause/seek/resume. Fresh real audio record/restore passed: position3181,
bookmark3157; restored position4133 with playback and queue preserved. No
Windows WIC execution, fresh OBS33/hosted matrix or production GUI acceptance.
No installation, OBS restart or release. Existing untracked cache retained.

# 2026-12-15 — Provider queue metadata runtime selection

Follow-up to the packed audit's metadata ambiguity. Verified actual dock
fetchProviderMetadata omitted explicit selected JS runtime flags, unlike
foreground extraction and collection import. The helper
metadataExtractorArguments now pins --no-js-runtimes plus the selected
Deno/Node path and retains exact provider extraction, bounded output,
20s timeout, cancellation and no-download behavior. Deterministic runtime
tests assert both Deno and Node selection and Twitch clip isolation;
production dock consumes the same builder. Full native/Core build and
configured CTest 19/19 passed. RED native queued metadata request lacked
these flags; a live dock argv-capture fixture proved flaky and was not
retained, replaced by deterministic shared command contract tests.
No new provider-network metadata qualification, installation, push or
OBS restart. Reviewed remaining audit ambiguities: strict lowercase
no_proxy gate is explicitly guarded by tests and documented as an FFmpeg
safety restriction; retired temp cache has a 2-item admission limit, but
exhaustive decoder-retirement races remain unqualified; leading HLS
DISCONTINUITY tag semantics remain unmodified pending a targeted
standards/player test. Existing untracked Python cache preserved.

# 2026-12-15 — Runtime path and stopped-media queue regressions

RED: relative bundled runtime falsely set updated; native Core source
failed to reopen a whitespace-equivalent URL after Stop. GREEN: compare
executable paths through the existing absolute/executable validation;
trim local Load input and compare selections using the source-update
identity. Tests cover relative bundled/manual paths, both padded URL
directions, same-URL Next and worker-thread Stop/Restart ordering.
Audit's proposed transport race does not hold for the installed Linux
libobs: local OBS source and installed binary show media actions enter a
mutex-protected FIFO and run on the source video tick; activation follows
the same tick path. No redundant mailbox added. Synthetic transport
regression is not active-decoder sanitizer coverage; OBS 33 and other
platforms remain unqualified for this change.
Full native/Core build, configured CTest 19/19, native Properties 11/11,
isolated real YouTube resume smoke exit 0 (1920x1080, 25 nonblack frames,
38 source and 41 mixed audio blocks, resume/seek/pause/teardown passed).
Logs /tmp/sm-transport-{red,green2,props,live}.log; live decoder diagnostic
log is private and may contain signed rendition URLs. No live installation,
restart or push. The audit's four speculative metadata/HLS/proxy/cache
questions remain open, not established defects.

# 2026-12-14 — Bug hunt: queue persistence and playlist admission

RED: queue-test accepted up to 100 long valid YouTube URLs although the
serialized result exceeded fromJson's 100000-character limit; playlist
Play import overran the same budget; actual loaded core module accepted
an overfull dock-path append and saved an invalid queue. GREEN: all
admission paths enforce the loader's existing size cap, rejecting without
altering admitted entries; Play import admits against original queue before
reordering newly admitted items; import validates URL length before
selection. Remote append reports queue_full for capacity rejection.
Focused queue/import tests and native core regression pass. Full build,
configured CTest 19/19 and 11 native Properties regression checks pass.
Logs /tmp/sm-hunt-{red,core-red,green,ctest,props}.log.
Previously oversized stored queues are not repaired by this preventive fix.
No live provider playback requalification, installation or push.
# 2026-12-14 — Prevent false unsaved Properties warning

Reproduced actual native OBS close confirmation on an untouched Streaming
Media Properties dialog with the previous module and no Aftermarket
dependency. The save callback wrote resume_bookmark into public settings,
which OBS compares as JSON against its editor-open snapshot. Save to
serialized private settings instead. Read legacy public bookmark at
creation and remove it before editor snapshot; load private bookmark
through OBS load callback after private settings are installed. A valid
private bookmark supersedes initial resolution through existing generation
cancellation. Retain actual user change confirmation and transport
semantics. RED /tmp/sm-props-red.log, GREEN /tmp/sm-props-final3.log
(11 native checks, including actual combo edit, paused-state persistence,
legacy stopped migration, and queued Stop/save while editor is open).
Configured CTest 19/19, both native and core module builds passed.
The native probe uses an offline extractor failure fixture: actual
network playback and decoder seek after private bookmark reload were
not requalified. Existing untracked __pycache__ is unrelated and retained.
Install verified module only; preserve bundled runtime and running OBS,
no push.

# 2026-12-12 — Selected rendition diagnostics (Twitcho review)

Existing native yt-dlp resolver already accepts combined HEVC/AV1 Twitch
HLS and 1440p cap; retained OBS decoder ownership and provider bounds.
Added allowlisted codec labels, bounded dimensions and fractional FPS
from the actual selected format (adaptive video/audio separately),
exposed via existing media info and dock status/tooltip. Unknown fields
omitted; no raw URLs or codec strings. RED missing metadata, GREEN
enhanced HEVC, AV1, H.264 fallback and signed-URL exclusion fixture.
Full build and configured CTest 18/18 including native core queue.
No real enhanced Twitch stream or hardware decoder qualification;
no new Streamlink negotiation, install or push. Existing untracked
cache preserved.

# Latest integration checkpoint — frontend-independent Streaming Media Core (2026-12-07)

- Optional CMake target `obs-streaming-media-core`, same native playback source code, resolver, audio handoff and recovery. No OBS frontend API, dock, WebSocket registration, async image source or managed runtime updates. Default OBS plugin target/install unchanged. Core ABI 1 exports canonical source URL validation and requires matching libobs module version. Host-provided or owned QCoreApplication.
- Broadcast UI explicitly loads the matching module, creates actual video/audio sources and uses existing media transport. OBS32.2.0: real public YouTube test produced decoded Program frames and non-silent native audio; disposable extractor 429 fixture proved native failure/stop, canonical URL persistence and audio registration without signed/query leakage. Both targets built; existing 12 CTest tests passed. Core not built/qualified against OBS33 or other platforms; no installed plugin replacement or push. Existing untracked cache preserved.
- Next: extend actual Broadcast UI queue/media management through existing native proc contracts and qualify remaining providers/runtimes. Camera work separate.

# Active work
Outcome: YouTube-first native OBS media source with reliable actual picture and
audio, ordinary transport controls, and no browser or full download.
Checkpoint: real isolated libobs smoke on yuzu-mint passed at 1080p (H.264/AAC
adaptive HLS). PLAY 1920x1080, 26 nonblack frames, 40 non-silent source-audio
blocks, 42 mixed-audio blocks, time 1068 ms, duration 634566 ms.
CONTROL pause=1 seek=1 resume_audio=1, time=50083 ms; process exit 0.
A preceding real smoke also passed combined 360p fallback with all controls.
Root cause of previous silent 1080p: chained QString::arg substituted percent
escapes in signed audio URL, so validated URL differed from playback URL.
Regression was observed red then green. HLS unknown audio codec appears null
in yt-dlp JSON; explicit video=none identifies candidate audio. Bounded curl
probe chooses accessible renditions; VOD media playlist snapshots are private.
Locked: standalone, no browser, no SRT relay, no whole-video cache, no secrets
in saved scene settings; keep OBS playback owner.
Remaining: hardware decode qualification, repeated samples and long sessions,
automatic recovery from expired URLs, source lifecycle/rapid switch and
multi-source tests, user-facing error/quality diagnostics, playlist/dock UX,
live qualification. No universal ad-removal or broadcast-rights claims.

Repeat on final formatted/hardened build: 1920x1080, 25 nonblack frames, 38 source and 40 mixed audio blocks; pause/seek/resume all passed, exit 0.

## 0.2.0 — dock and queue (2026-11-23)
Verified in isolated libobs: 1920x1080 adaptive playback, 25 nonblack frames,
38 source and 41 mixed audio blocks; pause/seek/resume all 1. Real Qt widget
source picker and decoded YouTube thumbnail passed; actual widget buttons
added, reordered, removed and advanced the queue into a second playback.
Seek near EOF followed by real decoder completion advanced to the next URL
with non-silent audio, AUTO_NEXT 1. Stop preserved queued entries. Source
and private FFmpeg child destroyed before core shutdown; canvas-owned scene
released during shutdown; process exit 0. Separate isolated full OBS 32.2
profile registered the Streaming Media dock and source and shut down;
unattributed 3 global OBS leaks (also seen in other isolated OBS profiles).
Tests 2/2. No active user OBS changes; installed v0.1.0 retained.
Locked: queue changes serialized in source tick; source owns advancement,
not the dock timer; original URLs only in persisted settings; validated
thumbnail ID and bounded fetch; explicit opt-in auto advance.
Remaining: automatic bounded fresh-URL recovery with resume, richer queue
metadata/thumbnail cards, hardware decode and multi-source qualification.

## 0.3.0 — WebSocket request intake (2026-11-23)
Vendor streaming-media registered through obs_module_post_load, using the
existing OBS WebSocket 5.7.4 RPC 1 server, not a second listener. Per-source
remote_requests opt-in defaults false. SubmitVideo takes an explicit source
UUID and a YouTube video URL; source tick owns admission and persists canonical
queue entries. Bounded receipts distinguish pending/queued/rejected; remote
admission rejects duplicates including current video, invalid URLs and full
queues. No immediate-play or arbitrary command endpoint. Real authenticated
WebSocket smoke against separate OBS 32.2 profile passed source discovery,
disabled default, wrong target, invalid URL, pending-to-queued receipt,
duplicate, queue snapshot, no autoplay, and disable. CTest 2/2. Isolated
test instance stopped. Existing user OBS configuration and installed v0.1.0
remain untouched. Next: Chatbus adapter/moderation and request attribution
if desired, automatic stream recovery, richer queue metadata, hardware
decode and multi-source qualification. No claims of viewer authentication
or public request server.

## 0.3.1 — theme integration (2026-11-23)
Native OBS icon class mapping, state-only play/pause icon updates, coalesced
theme/style/font/palette refresh, inherited typography, adaptive preview size
and DPR-aware thumbnail scaling. Theme regression observed red on old dock
(native class missing), green after implementation; 3/3 CTest. Real OBS
32.2 disposable profile opened the dock with the actual Colorway Fluffy Dark
theme; screenshot reviewed (native icons, text, inputs, sliders, queue).
Isolated OBS exited successfully. No production theme/profile edits or
replacement of installed binary. Previous production crash investigation
remains unresolved: 20:11 log ended after media resolution and preview spacing
labels; exact saved video passed standalone hardware-enabled smoke, while
an earlier distinct 20:07 crash recorded an Aftermarket fault.

## Production crash recurrence (2026-11-23 21:02 CST)
Production log 20-50-11: installed v0.3.0, source restored, UI Augment audio
envelope attached, combined VOD resolved 20:50:23, final log 20:50:44 after
four native OBS Preview spacing labels. Cinnamon removed the OBS tray icon
20:54:59; no corresponding kernel fault or core recorded. This permits a
hang/termination interpretation but does not establish either mechanism.
Correct earlier attribution: 20:07 Aftermarket core module was in a disposable
/tmp/aftermarket-layout-obs-smoke profile, not the production plugin path.
20:19 and 20:22 cores show libobs X11 hotkey thread null reply dereference
(offset e962e, obs-nix-x11.c key_pressed) during Qt application termination;
not sufficient to explain latest production incident. Theme v0.3.1 remains
uninstalled. No production profile or binary edits.
Isolated full OBS 32.2 with installed v0.3.0, installed Aftermarket and saved
YouTube URL/default hardware setting: authenticated GetMediaInputStatus
responded 15/15, playback cursor progressed to 19833 ms, shutdown logged
Freeing OBS context data. Not a reproduction of production crash: Xvfb,
minimal scene, no production envelope attachment or full plugin/filter graph.
Next discriminating evidence: whether production UI froze versus vanished;
capture live all-thread stack on a hang before exit, or use matching core
on spontaneous crash; test production source with HW off as a reversible
A/B without removing saved source. No root cause or fix claimed.

## Confirmed freeze (2026-11-23 21:14 CST)
User confirmed UI became unresponsive rather than disappearing spontaneously.
Latest 21:05 production launch failed rendition validation at 21:05:25, then
shut down normally at 21:12 with source and child destroyed. No OBS running
at investigation time. Yama ptrace_scope=1: no arbitrary debugger attachment
or security setting changes. Added scripts/obs-hang-debug.sh for a deliberate
GDB-parent launch of the existing OBS binary in a separate tmux server;
start refuses if OBS is already running, capture interrupts and collects
all thread stacks, resume explicitly continues. Private log with frame args
omitted. Fixture self-test using sleep passed actual GDB interrupt/snapshot.
No OBS launch or install performed. Next: launch via script when user wants,
then capture while frozen; investigate blocked thread/lock ownership.

## 0.3.2 — production freeze fix (2026-11-23)
Actual frozen process PID 254458, 21:59:04 final log. User collected GDB
all-thread backtrace at 22:03; stored privately at
~/.local/state/obs-hang-diagnostics/frozen-threads.txt. Relevant stacks:
LWP 254458 main thread MediaDock::refresh -> obs_source_get_width;
LWP 254473 graphics thread nested obs_source_get_width; LWP 257982 decoder
obs_source_output_audio -> Source::audio -> obs_source_output_audio.
libobs implementation holds source filter_mutex through audio capture
callbacks and while invoking get_width. Parent size callback called child
get_width; decoder capture called parent audio output. Opposite lock order.
Fix: bounded preallocated PCM handoff, independent consumer, generation
invalidation, no sink invocation while queue locked; atomically sampled
decoder dimensions, dock reads status snapshot. Actual deferred decoder
update signal gates output admission; child EOF signal captured atomically
so decoder reconnect cannot hide terminal state. No external publication.
Tests: first stress completed 68421 dimension queries, 1080p picture/mixer
audio, controls, dock, next playback, teardown; EOF auto-advance failed.
Second stress completed 62306 queries; stop preserved queue; EOF failed,
logging premature terminal timestamp 23 ms. Identified update admission
race and adjusted near-end test to observe actual seek position.
Intermediate full OBS 32.2 isolated profile with Aftermarket and actual saved
URL/default HW setting responded to 15/15 WebSocket health checks, playback
reached 21200 ms, clean process exit. Not full production environment.
CTest 4/4; audio handoff blocked-sink test 100 repeated passes.
EOF and final installation verification recorded below.

Final v0.3.2 regression: observed near-end seek at 626590 ms; decoder
reported natural end at observed watermark 634583 / 634566 ms despite
clock reset. VodProgress regression rejects stale position after backward
seek. Final real libobs smoke (deadlock-fix-smoke4.log) exited 0:
1920x1080, 25 nonblack frames, 38 source / 40 mixed audio blocks,
pause/seek/resume, dock thumbnail, queue edit/next/auto-next/stop preservation
all passed; 55493 concurrent dimension queries, source teardown passed.
CTest 4/4. Installed atomically after backup, without restarting active OBS.
Production retest still required on the full plugin graph.

## v0.4.0 — bounded playback recovery
Renamed remote now points to myrqyry/streaming-media-source, verified private.
Existing module name and source ID retained for scene compatibility.
Recovery enabled by default, configurable per source; two attempts per
selected video, one/three second backoff on the video tick. Fresh resolution,
resume VOD near the last observed position with output gated until seek
confirmation; live retry has no seek. Manual stop/restart/change cancels
scheduled recovery; queue remains intact. No initial extraction retry,
silent-stall watchdog or general provider expansion yet.
Deterministic recovery test red before implementation, then CTest 5/5.
Actual libobs smoke with SMOKE_RECOVERY=1 exited 0: forced unexpected stop
of private decoder at 50866 ms, fresh resolution and restored position/mixer
audio, second attempt cancelled by parent Stop, queue intact, 33895
dimension queries, source teardown. This was a decoder interruption, not
a real network outage. Normal live-network smoke exited 0: 1080p picture
and audio, pause/seek/resume, dock thumbnail, queue edit/next/auto-next,
stop preservation, 55848 concurrent dimension queries and teardown.
Previous v0.3.2 installed full OBS resize test: actual mouse source resize
1.0 to 2.035 and back to 1.002, window-border resize and additional window
size changes while playback continued; clean exit. Fit to Screen shortcut
not separately verified.
Public release possibility raised, not authorized. RELEASE_CHECKLIST.md
records licensing, history privacy, packaging, validation and documentation
gates. Repository remains private. No new install or push in this slice.
Next: visual queue metadata and compact playlist controls; public package
and screenshot/issue documentation after license/history review.

## v0.4.1 — visual playlist rows and drag ordering
Native palette-aware thumbnail/title/channel delegate, bounded asynchronous
oEmbed and fixed-host JPEG fetching for visible rows only, 128-entry
in-memory ID cache, one queue request in flight, unavailable metadata
fallback. No yt-dlp subprocess per queue item. Original URL persistence
unchanged. Drag captures source/queue snapshot and sends existing move
command only if still current; native highlight insertion indicator.
Metadata tooltips escape HTML. Playlist parser and insertion-target
tests red before implementation, then CTest 6/6. Real libobs playback
smoke passed with titles and thumbnails for both queue entries, normal
move controls, EOF auto-next, 55420 dimension queries, clean teardown.
Real X11 drag smoke exited 0: PLAYLIST_METADATA 1, PLAYLIST_REORDER 1,
AUTO_NEXT 1, QUEUE edit/next/stop preservation 1, 50949 dimension
queries, clean teardown. Final tooltip-only edit rebuilt and passed
CTest 6/6; actual OBS 32.2 Fluffy Dark isolated dock rendered two
resolved rows and one fallback while 1080p playback progressed.
Screenshot saved in build/playlist-theme.JMIZXi/playlist.png (not
tracked). Remaining: durations, remaining time, shuffle/repeat;
automatic silent-stall detection, public-release checklist.
No installation, push, visibility change or production restart.

## v0.5.0 — self-contained media runtime
Official yt-dlp Linux standalone 2026.11.23 and Deno 2.9.8 pinned
by upstream release asset SHA-256 and size, both verified and executed.
scripts/prepare-runtime.py prepares the bundle from official release
assets; CMake stages the executable pair in data/runtime. OBS module
data discovery prefers the complete bundled pair, with complete system
yt-dlp + Deno/Node fallback for source-only builds. No external curl:
Qt HTTPS probes enforce the same 1 MiB response limit, cancellation,
5-second overall deadline and validated HTTPS googlevideo redirects.
CTest 7/7 including runtime precedence, executable permissions and URL
validation. Actual staged module playback smoke exited 0: 1080p video,
source/mixed audio, pause/seek/resume, visual metadata, reorder, next,
natural EOF auto-next, queue preservation, 46974 dimension queries,
teardown. Second smoke ran with a fresh HOME and empty PATH, exited 0:
bundled Deno logged, real playback/audio restored after injected child
stop at 50133 ms, second retry cancelled, queue preserved, 27404 queries
and teardown. No system extractor, Python, JS engine or curl needed at
runtime. Staged module build ID 151911b621c1616f00586ced9b2577210ee24919.
Local runtime size 131 MiB uncompressed, Linux x86_64 only. No binaries
tracked; build/bundle-stage-path records tested stage. In-dock updater
and full upstream binary redistribution compliance remain future work.
No production install or restart, push or visibility change.

## v0.5.1 — opt-in extractor updates
Dock engine menu checks stable upstream yt-dlp release on request, validates
exact asset URL, HTTPS redirect hosts, size, API SHA-256, and candidate
--version before atomic activation. Versioned executables live in the OBS
plugin configuration directory. Bundled original stays untouched; rollback
clears active marker without removing running executable. New bundle
version beats stale override. Bounded worker, cancellation at dock shutdown,
cross-process update lock; no automatic background updates. Deno pinned.
Real offscreen dock action test upgraded official 2026.10.26 to 2026.11.23,
second check reported up-to-date, rollback restored original, destruction
during check succeeded. Real staged updated-extractor playback with empty
PATH and fresh HOME: 1080p video and mixer audio, seek, pause/resume, injected
decoder interruption, fresh resolution and position restored, manual Stop
cancelled second retry, queue preserved, 28870 concurrent dimension queries,
clean teardown. CTest 8/8. Preserved exact upstream tagged license notices
under third-party/ and staged with bundle. GPLv3+ standalone yt-dlp confirmed
from upstream README; corresponding-source obligations and Deno dependency
notices still need public distribution review. No public release, production
install or push. Stage recorded in build/runtime-updater-stage-path.

## v0.5.1 — package and repository checkpoint (2026-11-24)
CPack generates a local Linux x86_64 TGZ with the correct
obs-streaming-media/{bin/64bit,data/runtime} layout and SHA-256 sidecar.
Bundled archive in build/packages/streaming-media-source-0.5.1-linux-x86_64-bundled.tar.gz
(80 MiB). Checksum, executable permissions, notices and linked library
resolution verified. Extracted archive smoke ran with empty PATH and fresh
HOME; exit 0, 1080p video/audio, pause/seek/resume, metadata and queue
reorder, natural EOF advancement, stop preservation, 43944 concurrent
dimension queries and teardown passed. CTest 8/8. Captured current v0.5.1
dock from isolated OBS 32.2/Colorway Fluffy Dark with disposable demo
scene; clean process exit, OBS reported 3 memory leaks (not attributed).
README screenshot, installation/troubleshooting, GitHub bug template
added. Common credential-pattern scan across reachable commits returned
no matches; historical machine-specific notes still require public
review. Local package only; no release assets uploaded, no production
installation, no change to repository visibility. Owner requested push
to existing private remote. Public license choice, corresponding-source
and Deno dependency obligations, and cross-distro ABI qualification remain
open. No history rewrite.

## v0.6.0 — playlist link import
Dock accepts supported static public YouTube playlist URLs. Mixed video/
playlist links offer This video or Entire playlist. Queue appends in order
without interrupting playback; Play selects first and prepends remainder,
enabling auto-advance without evicting previous queue. One flat-playlist
enumeration, at most 101 entries, 45s deadline, 4 MiB cap, cancellable,
bound to selected source UUID. Source applies validated batch on video
thread and reports actual counts through bounded receipt bookkeeping.
Titles/channels/durations cached by video ID; queue summary shows known
duration and unknown count; URLs persist, imported metadata not persisted.
Known inaccessible entries skipped; unknown availability may fail later.
Red test missing import API before implementation; CTest 9/9.
Actual bundled engine with empty PATH and fresh HOME, public Blender
uploads playlist: cancel left one original entry; Queue added 99 entries
and preserved original playback and entry, metadata/summary passed;
Play selected first, kept 100 upcoming including old entry, enabled
auto-advance, real new playback/mixer audio passed. Import smoke exit 0,
24178 dimension queries, teardown. Normal regression exit 0: 1080p,
transport, thumbnails, reorder, EOF/auto-next, queue edit/stop preservation,
50741 dimension queries and teardown. Mixed-link menu and source-change
cancellation not separately exercised in live smoke. No production install
or push. Concurrent CI documentation files outside this slice left untouched.

## Linux OBS32 CI and README consolidation (2026-11-24)

- Reuse the source-pinned SDK approach from Framerot, strict native testing
  and install-layout verification from Timeline, and product-first README
  conventions established across the OBS plugin portfolio. The initial
  Aftermarket and Streaming Media pilots share identical self-contained
  verification helpers; do not introduce a remote shared-workflow dependency
  until the hosted jobs qualify.
- Downloaded and SHA-256-verified OBS 32.2.0, built its SDK locally in an
  isolated directory, and clean-built committed source 0dc4ed0 plus the
  scoped CI changes. All 9 native CTest cases passed; no skips.
  Staged package contained only the expected native module; no embedded
  RPATH/RUNPATH or unresolved shared libraries, and both libobs libraries
  resolved to the freshly built SDK. Checksum and extracted bytes verified.
  Archive SHA-256: 8ab4f6c45a068f030f5f9fe852de6728c8a708f68575194206b479538b7c948e.
  Evidence: /tmp/obs-ci-pilots.Kk7s56/streaming-current-ci.log.
- README relative link regression, shell syntax and YAML structure passed.
  Hosted GitHub Actions runs are not yet established; no push, release,
  source export, production installation, or OBS restart. Streaming Media's
  CI deliberately excludes bundled yt-dlp/Deno and live network playback;
  release licensing and wider platform qualification remain separate gates.

## License preparation and public CI status
Repository visibility confirmed PUBLIC. Previously budget-blocked Linux
Actions run 45412791743 attempt 2 completed successfully at ff306cd.
Owner asked to determine licensing; Desktop Commander invocation taken
as permission to prepare a local GPL-3.0-or-later adoption checkpoint,
not explicit permission to publish the license. Full GPLv3 text copied
verbatim from the installed common license, README selects version 3 or
later for original project work, third-party terms preserved separately.
Checked OBS/libobs and pinned obs-websocket GPLv2-or-later headers; Qt
GPLv3 route available. docs/licensing.md records source offer, provenance,
dependency boundaries and preferred module-only distribution plus
consented verified first-run upstream executable downloads. First-run
provisioning and cross-platform selection are not implemented. Bundled
third-party source/notice obligations and exact linked dependency review
remain public binary release gates; no binary publication.
CMake installs license and guide in data/licenses. Before change,
staged installation lacked the license; after, both files match the
source. CTest 9/9. Fresh pinned OBS32 SDK verifier exit 0, 9 tests,
exact module-plus-notices allowlist, dependency and archive checksum
validation; both extracted notices match originals. README links passed.
No production install, push, or release. Await owner confirmation before
publishing the prepared license checkpoint.

## User-installed runtime setup
Owner prefers straightforward official download links/instructions rather
than requiring runtime redistribution or automatic provisioning. Added
docs/runtime-setup.md with platform-specific pinned asset links, SHA-256
values verified against the official yt-dlp 2026.11.23 and Deno v2.9.8
GitHub release metadata, and file placement/permission/refresh instructions.
Dock engine menu opens official download pages, writable runtime/manual
directory, setup guide and status refresh. Complete pinned bundle stays
first, complete manual pair next, then system fallback; incomplete pairs
are never mixed with manual files. Windows executable naming prepared but
native Windows/macOS builds are not qualified. Manual files are supplied
and checked by the user; no automatic verification or download claimed.
Manual installs require replacing the files while OBS is closed; updater
and rollback remain specific to Linux x86_64 bundled installations.
Red runtime-test missing manual selection API; green CTest 9/9 including
complete/incomplete manual pairs, precedence and empty path. Real isolated
libobs smoke used empty module data, fresh HOME, empty PATH, and official
runtime executables linked into the manual config directory. Logged
user-provided Deno runtime, 1080p video/mixer audio, transport, playlist
cancel/99-item append without interruption, first-video playback,
40608 concurrent dimension queries and teardown; exit 0. README links
passed. No production install or public push; guide URL becomes available
on master when the prepared local commits are published. License
checkpoint remains local pending owner approval.

## Twitch provider expansion — feature/twitch-media
Owner approved provider-specific validation rather than unrestricted yt-dlp
input, starting with Twitch live channels and clips; audio-only is desired
later, not part of this slice. Branch from verified master 4dba700, separate
from ci/native-platforms / PR #1. Retain streaming_media_youtube source ID
and OBS FFmpeg playback/audio ownership. New source display name is
Streaming Media. Existing YouTube playlist import and preview stay separate.
Canonical Twitch channel and clip inputs, exact extractor selection,
provider-specific CDN checks and bounded HTTPS preflight; live HLS rejects
foreign/relative segment URLs, nested masters and URI-bearing tags in the
initial response. Ongoing FFmpeg live refreshes are not host-filtered by
the Qt validator; protocol whitelist excludes file and HTTP. Not a general
network sandbox. Twitch clips use progressive MP4 with ftyp preflight and
forced MOV/MP4 demuxer; unknown codec metadata from TwitchClips is accepted
only for MP4, explicit missing tracks rejected. Three public clips observed
the exact d1ndex63qxojbr.cloudfront.net host; no generic CloudFront allowance.
Mixed-provider queue, canonical alias dedup, source/dock inputs, opt-in
request path wired; remote WebSocket integration not separately live-tested.
Twitch queue uses URL labels until playback; thumbnails/metadata prefetch,
offline waiting, VODs, audio-only, authenticated/DRM streams deferred.
RED: new provider API and real Twitch clip missing-codec tests; GREEN all
9 CTest tests. Final isolated real Linux libobs smokes with fresh HOME and
empty PATH, bundled official runtime, both exit 0:
- build/twitch-final-live.log: lofigirl live 1920x1080, nonblack16,
  source audio27, mixed26, queue/continuing/stop/preserved all 1,
  7154 dimension queries, source released.
- build/twitch-final-clip.log: public Lofi Girl clip 1080x1920, duration60012,
  nonblack28, source audio42, mixed45, pause/seek/resume all 1,
  queue/continuing/stop/preserved all 1, 21739 queries, source released.
- build/twitch-youtube-regression.log: earlier same provider slice,
  YouTube 1920x1080 audio/video and transport, public playlist cancel,
  append99, metadata, first-video autoplay; 33081 queries, exit 0.
  Last small Twitch-only UI/canonicalization and clip changes followed
  by full deterministic tests; YouTube smoke not repeated after them.
No production install, restart, merge or push. Native CI PR unchanged.
Retain this feature branch until native CI is integrated; then reconcile
and qualify Windows/macOS Twitch paths. Real live long-session and recovery
remain unverified; no claims about ad removal or broadcast rights.

## Provider metadata enrichment
Owner requested pulling as much useful information as available. Context7
yt-dlp official README/CONTRIBUTING fields consulted (/yt-dlp/yt-dlp);
verified actual pinned runtime responses for live Twitch, clip and YouTube.
Optional fields are omitted, not fabricated; no raw format JSON propagated.
Normalized metadata (bounded plain text, author vs uploader, description,
category, date, counts, duration, reported resolution list and validated
thumbnail) travels through a separate read-only source info procedure.
Current item reuses playback extraction; no duplicate extraction required.
Dock displays compact author/category with escaped tooltip details. Twitch
image host exact static-cdn.jtvnw.net, HTTPS/default port/no credentials,
no redirects, 1 MiB and bounded JPEG/PNG/WebP dimensions. Visible Twitch
queue rows use one metadata-only QProcess at a time, exact extractor,
20s timeout, 4 MiB stdout, no media download, cancelled on source change
or shutdown. Cache keyed by canonical provider URL (existing YouTube IDs
retained), session-only; current metadata also populates matching rows.
YouTube queue oEmbed path retained. Live counts/preview are snapshots,
not periodic polling. Offline/missing fields fall back to labels; failed
lookup not automatically retried until cache eviction/session change.
RED missing metadata API; GREEN 9/9 CTest. Actual isolated Linux OBS
with empty PATH and fresh HOME:
- build/info-live.log exit 0, 1920x1080, nonblack16/audio25/mixed23,
  current author/details, current thumbnail, queued clip metadata and
  thumbnail, uninterrupted audio, queue/stop/preservation all 1;
  9835 dimension queries. Screenshot build/twitch-live-info.png.
- build/info-clip.log exit 0, 1080x1920, nonblack29/audio44/mixed46,
  pause/seek/resume 1; current/thumbnail/queued live metadata/continuing
  all 1; 15864 queries. Screenshot build/twitch-clip-info.png.
- build/info-youtube-regression.log exit 0, 1920x1080,
  nonblack26/audio39/mixed40, transport all 1, playlist cancel/import99,
  no playback interruption, metadata/first play all 1, 28898 queries.
README links passed. No production install/restart or push, PR #1 unchanged.
Remaining: audio-only and Twitch VODs, richer user-requested live info if
extractor exposes it, provider metadata refresh policy, native platform
qualification. No continuous stats or extra Twitch API credentials.

## Completed public Twitch VOD support
Owner requested Twitch VODs. Added exact numeric canonical URL path,
shared twitch:vod/TwitchVod extractor selection for playback and queue
metadata, canonical duplicate detection and VOD labels. Public samples
2928653119 (MPEG-TS, 33077.044s) and 2931942986 (fragmented MP4,
33514.267s) resolved via pinned yt-dlp; both use the observed exact CDN
d2nvs31859zcd8.cloudfront.net. Bounded finite HLS snapshots normalize
relative media/init URIs against the validated final HTTPS response URL.
Reject missing ENDLIST, foreign/local/non-HTTPS segments, nested playlists,
encryption and unrecognized directives. No generic CloudFront widening.
Private snapshot only, native OBS decoder streams the media on demand.

Actual initial VOD tests revealed native OBS clock uses stream PTS
(8502.448s TS, 62.044s fMP4 actual ffprobe start_time). Native zero-relative
seek failed for both. VodClock captures first observed positive decoded
PTS per epoch, rebases elapsed time and TS native seek/recovery targets.
Sampled TS origin approximately 2s after true PTS origin; not frame-exact.
TS near-end natural EOF works despite initial/reset native seek warning.
fMP4 native seek scanned many segments and did not resume reliably.
Implemented bounded segment index/slice using EXTINF, media sequence,
initialization map and discontinuity state. fMP4 seeks re-resolve and reopen
a private playlist at the containing segment; child native seek disabled.
Full duration and segment timeline offset preserved. Manual seek requests
epoch-tagged, processed on video tick, desired paused state carried across
reopen. Recovery reuses same segment path; seek while remaining paused and
interrupted-VOD recovery not independently real-qualified. Long uninterrupted
timestamp-wrap playback not tested. Time query arguments stripped.
Unsupported encrypted/ongoing/unusual HLS VODs rejected.

RED/green parser, clock, slice and queue tests, all 9 CTest cases pass.
Real isolated Linux OBS, fresh HOME/empty PATH, pinned runtime:
- build/twitch-vod-indexed.log exit 0: public fMP4 1920x1080,
  nonblack32/source audio52/mixed51, pause/seek/resume 1, 120000ms
  segment start and time120368, near-end indexed 33500000ms start,
  natural EOF position33514233 / duration33514267, metadata/current
  thumbnail/queued VOD metadata and audio after automatic TS next all 1,
  30791 dimension queries and source teardown.
- build/twitch-vod-final-ts.log completed test: public TS 1920x1080,
  nonblack31/source audio127/mixed127, pause/seek/resume 1, time121190,
  natural EOF position33075024/duration33077044, VOD_INFO all 1,
  auto advanced to fMP4 with audio; 23176 queries and source teardown.
- build/twitch-vod-final-youtube.log exit 0: YouTube 1920x1080,
  nonblack26/source audio40/mixed41, pause/seek/resume and thumbnail 1,
  playlist cancel/import99/uninterrupted/metadata/first autoplay 1,
  23215 dimension queries and source teardown.
README/CHANGELOG/AGENTS updated; no production install or restart, no push,
cross-platform PR untouched. Remaining audio-only, offline waiting,
live refresh, cross-platform playback and broader VOD qualification.

## Kick provider — live, clips, completed VODs
Owner requested Kick support and invoked Desktop Commander plus API
Documentation Checker. Checker received the explicitly observed yt-dlp
CLI/JSON interface; returned success with no HTTP endpoints, as expected
for CLI rather than official API. Actual pinned extractor and native
playback evidence, not a claimed official HTTP API contract.
Integrated MediaProvider::Kick, exact canonical public channel, UUID VOD
and clip routes, dedicated kick:live/kick:vod/kick:clip extractors and
response keys. Provider-specific media and thumbnail host checks;
live-video.net subdomains, stream.kick.com, clips.kick.com and exact
observed d26yk4zpyhjeeq.cloudfront.net. No arbitrary CloudFront allowance.
Live prefetch URLs validated; finite HLS snapshot validates relative
segment URLs and explicit bounded byte ranges for Kick. Unknown clip
codec/height accepted only for the observed single HLS format; cap
cannot be enforced when height is absent. Existing generic provider
metadata pipeline includes viewer counts and category. Live image HTTP
403 and archived VOD missing thumbnail; no bypass. Clip image passed.
Ongoing VODs rejected; channel collection enumeration observed but imports
not implemented. No official API credentials, auth or DRM work.

RED/green tests for URL/extractor, provider isolation, live prefetch,
byte ranges, clip format and mixed queue. Clip EOF initially failed:
decoder duration 32000ms vs reported 30000ms, normalized highwater
29973ms. Bounded clip duration reconciliation accepts positive reported
duration within 3s of decoder duration; early interruption still rejected.
Kick VOD native near-end seek initially required recovery. Generalized
existing indexed fMP4 slicer to TS specifically for completed Kick VOD;
byte-range inputs explicitly rejected by slicer (clips retain native seek).
Segment-aligned, not frame-exact. Final CTest 9/9; README links pass.
Real isolated Linux OBS, fresh HOME, empty PATH, pinned runtime:
- build/kick-live.log exit 0: 1920x1080, nonblack18/source audio30/mixed29,
  current info and viewers 1, queued clip metadata+image 1, continuing
  and stopped 1; live image 0, 16762 dimension queries, source released.
- build/kick-eof-fix.log exit 0: 1920x1080, nonblack38/source audio154/
  mixed132, pause/seek/resume 1, duration30000, thumbnail1, queued
  VOD metadata1, EOF 29973/30000 natural1, automatic next VOD audio1,
  25160 queries and source teardown.
- build/kick-vod-indexed.log exit 0: 1920x1080, nonblack30/source audio49/
  mixed48, duration40955651, pause/seek/resume1, segment120000, elapsed
 120361, near-end segment40940450, natural EOF40955631/40955651,
  advanced to clip with audio1, metadata/queue/stop1, VOD thumbnail0,
  44056 queries and source teardown. No recovery needed on final run.
Earlier successful native VOD and failed clip EOF runs retained in build.
Previous provider deterministic regressions pass; real YouTube/Twitch
network smokes not rerun after Kick changes. Broader CDN/format coverage,
uninterrupted long-duration playback, audio-only, collections, Windows/
macOS live playback remain unqualified. No production install/restart,
push or merge; PR #1 untouched.

## Generated playback previews
Owner approved generating our own thumbnails from already decoded video
instead of scraping Kick gallery/RSC or trying to bypass image HTTP 403.
Shared current-media capture uses OBS graphics texture render and staging
readback on separate video ticks, max 320x180 preserving aspect, RGBX
copy with validated stride/size and bounded base64 proc transfer once
per playback epoch. Dock requests only when visible and video is
playing/paused; request expires after 2s, blank captures retry at most
once per second. No extra media download or decoder. Captured images
take precedence over provider images and are reused by matching queue
rows in existing session-only bounded cache; unplayed items still rely
on provider metadata/images. Fallback provider fetch retained when
playback has not supplied a frame. No continuous preview or persistent
thumbnail files. Existing source ID and playback owner unchanged.
Red/green tests for dimensions, row stride, color and malformed payload
in dock-theme-test; CTest 9/9. Real isolated Linux OBS smoke
SMOKE_GENERATED_PREVIEW=1, fresh HOME/empty PATH, pinned runtime:
- build/generated-preview-vod.log exit 0, previously qualified Kick VOD
  1920x1080, source/mixed audio52, pause/seek/resume all 1, captured
  preview and cache reuse and continued audio all 1, next queue metadata,
  stop and teardown passed, 14384 dimension queries.
- build/generated-preview-smoke.log Nickwhite Tuesday Livestream:
  captured=1 and queue_cache=1, but audio resume/continued=0 and H264
  invalid NAL/concealment warnings after seeking before preview request.
  Entire smoke exit 1; exact recording playback issue not resolved.
  Preview capture itself worked. Do not claim full Nickwhite playback.
  Sample image build/generated-preview-smoke.png overwritten by final
  successful known VOD smoke. Windows/macOS graphics and fresh
  YouTube/Twitch network smokes not independently qualified.
No production install, restart, merge or push.

## Exact DOOM 64 playlist diagnosis and local update
Owner reported https://www.youtube.com/playlist?list=PL405KaL3g2_esG8xHAilxHDaqd9aLM28s does not queue or play.
Running OBS log and installed binary confirmed v0.3.2, which predates
playlist import; current feature branch module v0.6.0. Both pinned bundled
and system yt-dlp extracted all four public playlist entries successfully.
Parameterized existing smoke harness with SMOKE_PLAYLIST_URL and
SMOKE_PLAYLIST_COUNT, preserving default capacity regression.
Real isolated Linux OBS build/doom-playlist-smoke.log exit 0:
1080p audio/video and transport, cancellation, all four videos queued
alongside existing item, no playback interruption, metadata, first video
selected and actually played, autoplay enabled, 27803 dimension queries,
source released. CTest 9/9. No importer code change necessary.

## Native CI integration
Owner merged PR #1 at 6f38c4f (head bf0a32d). Hosted master run
45528453220 completed successfully on Linux x86_64, Windows x64,
macOS Apple Silicon and macOS Intel: pinned OBS 32.2.0 SDK build,
regression tests and package verification. Windows headless Qt fix
confirmed. Local master fast-forwarded to origin/master. Integrated
merged baseline into feature/twitch-media without rewriting history.
Single conflict in dock-theme-test resolved by retaining both the
generated-preview assertions and native startup diagnostics. Combined
feature branch rebuilt locally: 9/9 CTest, 4/4 Python verifier tests,
minimal backend dock test and README link check pass. Native hosted
qualification applies to merged baseline only, not the newer Twitch,
Kick and generated preview changes. No feature push or install/restart.

## Combined provider branch pinned-SDK packaging gate
At f15a16d, ran the actual Linux CI driver against the pinned OBS 32.2.0 SDK in
/tmp/obs-ci-pilots.Kk7s56/obs32/sdk using a fresh Release Ninja build.
Evidence: build/provider-ci.2QKbza/verify.log, ctest.xml, SHA256SUMS.
All nine CTest results passed, all four verifier Python tests passed, README
links checked, exact module-and-notices payload, no RPATH/RUNPATH or unresolved
libraries, archive checksum and extracted module equality verified. No bundled
runtime or local user artifacts in the test archive. Local qualification only;
Windows/macOS qualification of this combined branch requires hosted CI. Public
branch publication remains pending explicit owner intent per AGENTS.md.

## OBS 33 dual-SDK qualification
Added pinned OBS 33.0.3 alongside 32.2.0. Verified actual upstream
source archive SHA and WebSocket revision/header SHA. Native dependency
release 2026-10-23; upstream Windows boolean fix already present, exact
macOS framework export patch still applicable. Eight-job matrix with
Ubuntu 26.04 for OBS 33 and version-specific package layout (root module
on Linux/Windows, same macOS bundle). RED/green seven verifier tests.
Pinned OBS 32 Release regression and package gate 9/9 passed at
build/obs32-regression.zDTVj8; modern layout staged with identical OBS32
module bytes. No OBS33 compile or playback claim. Updated README, CI
guide, runtime setup, changelog and release checklist. Owner explicitly
authorized push; feature branch push triggers CI, no merge/release/install.

## Streaming Audio initial implementation
Owner requested audio version with SoundCloud, YouTube, Bandcamp, Spotify if
possible. Local feature/streaming-audio branched from d0bc246 (published video
provider/OBS33 qualification branch). Separate streaming_media_audio source
with audio-only flags, shared private FFmpeg child, transport, queue, dock and
opt-in WebSocket request plumbing. Audio readiness uses received audio for the
current epoch instead of video width. Dedicated progressive HTTPS formats only;
YouTube AAC/Opus, SoundCloud cf-media.sndcdn.com MP3 (extractor protocol label
http but URL must be HTTPS), Bandcamp t4.bcbits.com mp3-128 public stream only.
Exact extractor identities, no generic extractor, no DRM or combined-video
fallback, no cookies/purchased-download paths. Metadata includes artist/album
and exact observed artwork hosts. Source-specific URL validation prevents
audio-only providers entering video-source commands and vice versa.
Spotify official playback APIs do not expose direct full-track audio; not
implemented. Collections other than existing YouTube import, live/HLS audio,
broader CDN coverage and direct audio recovery remain unqualified.
RED/green resolver tests and 9/9 CTest passed. Real isolated Linux OBS 32.2
with pinned runtime, fresh HOME/empty PATH:
- build/audio-yt-smoke.log exit 0, zero video frames, source audio40/mixed42,
  pause/seek/resume all1, duration634624, EOF natural1, queued Bandcamp
  artwork and automatic advancement with mixer audio, source released.
- build/audio-bandcamp-smoke.log exit 0, audio39/mixed44, duration165564,
  controls/artwork/queue/EOF advance to SoundCloud all1, zero frames.
- build/audio-soundcloud-smoke.log exit 0, audio38/mixed44, duration447007,
  controls/artwork/queue/EOF advance to YouTube all1, zero frames.
All three released source; scene weak ref not expired at measurement (existing
harness boundary). No fresh video network regression, audio playlist/remote
request smoke or Windows/macOS/OBS33 audio playback qualification. No install,
restart, push or release authorized for this new audio branch.

## Audio collection imports and unencrypted SoundCloud HLS
Public SoundCloud sets and Bandcamp albums accepted only by audio source.
Exact collection extractors, bounded flat playlist JSON, provider-scoped
entries, same-host Bandcamp tracks, secret-token rejection and existing
100-entry queue capacity; Play prepends remaining entries, Queue appends.
SoundCloud API-only track URLs are skipped; flat metadata cannot guarantee
availability or DRM status. Playback failure remains explicit, not auto-skip.
SoundCloud finite AAC fMP4 HLS on observed
playback.media-streaming.soundcloud.cloud uses validated snapshot and
indexed seeking, no encryption keys, no foreign segment hosts.
RED/green resolver and collection tests, nine CTest tests passed.
Real OBS 32.2 audio import logs:
- build/audio-import-bandcamp.log: 11 tracks, cancel/append/uninterrupted
  playback/metadata/play first/autoplay all pass.
- build/audio-import-youtube.log: owner's four-track DOOM playlist, same
  assertions pass.
- build/audio-import-soundcloud-final.log: five of six entries queued,
  one unsupported URL skipped, first track DRM-protected, metadata and
  playback assertions fail.
- build/audio-sc-collection.log: five of eight entries queued; three
  unsupported URLs skipped; smoke expected eight so full test fails.
- build/audio-sc-hls.log: zero frames, real mixer audio, pause/seek/resume,
  indexed near-end seek, natural EOF at 207568/207619 ms and advance to
  Bandcamp with mixer audio passed. Current artwork absent; full smoke
  fails that assertion. No claim of complete SoundCloud qualification.
Owner explicitly requested installation then push. Preserve previous
installed module, runtime pair and active OBS process; no restart or merge.
Feature branch CI enabled for hosted qualification; no release.

Installed updated audio-capable module atomically into existing OBS 32
user plugin directory, preserving the previous binary in
build/installed-backups and retaining the existing runtime and data.
Installed bytes matched the freshly checked build. OBS was not restarted.
Final deterministic verification: 9/9 CTest, 7/7 native verifier tests and
README links passed. New branch publication authorized by owner.

## Experimental TikTok video route
Owner requested TikTok in the video source. Local feature/tiktok-video
from merged origin/master a1a7f0d (includes PRs #2 and #3).
Pinned yt-dlp 2026.11.23 extracted several public test posts: TikTok exact
key, combined H264/AAC HTTPS MP4, typically 576x1024, hosts
v16-webapp-prime.us.tiktok.com / v19-webapp-prime.us.tiktok.com,
thumbnail p16-common-sign.tiktokcdn-us.com. Other posts explicitly IP
blocked or unavailable. All sampled media probes failed; patrox sample
403 Akamai TCP_DENIED Access Denied even with full extractor HTTP headers,
and bare ffprobe failed. Signed expire date 2026-11-27 04:18:19 UTC vs
response 2026-11-25 04:17:53 UTC, so not an expired URL explanation.
No signed URLs recorded, no bypass or credentials attempted.
Experimental canonical public post route, exact extractor/CDN allowlist,
combined known H264/AAC MP4 only, portrait short-edge cap, MP4 ftyp
preflight, queue labels and thumbnail allowlist. Video source only.
RED/green resolver coverage incl fallback, DRM, unsafe hosts, source
isolation. 9/9 CTest passed. Real isolated OBS test
build/tiktok-native-tiktok.log exit1: explicit no-reachable-MP4 error,
width0 height0 frames0 source_audio0 mixed0 state7, source released.
This is a verified failure path, NOT successful TikTok playback.
YouTube regression build/tiktok-native-youtube.log exit0:
1920x1080, source audio38/mixed40, controls and four-entry DOOM playlist
cancel/import/playback all pass, source released.
Blocker: accessible public TikTok media response for native HTTPS decoder.
Next: test a reachable public full-post URL; verify actual video/audio,
pause/seek, portrait preview, queue metadata/EOF/transition. Short links,
live and photo posts intentionally out of scope. No install/push.

## TikTok owner-sample playback checkpoint
Owner supplied public post 7692602971711982879. All separate HTTP probes
returned 403, but bundled yt-dlp's ordinary downloader succeeded without
cookies, with a 10 KiB test and complete 9,687,204-byte MP4. FFprobe
confirmed H264/AAC, 576x576, 155.505011s. Added provider-only temporary
download path: exact extractor, post identity, known size <=64 MiB,
validated format ID/host/codec selector, four candidates, 45s download
deadline, cancellation by epoch, disk reserve and completed size/ftyp
checks. Quoted URL-prefix filter required by yt-dlp. Temporary ownership
transfers to decoder, retired on update and removed on normal teardown.
Added observed p19 artwork host. No browser or cookie fallback.
RED/green resolver candidate tests, 9/9 CTest. Final isolated smoke
build/tiktok-owner-native2.log exit0: 576x576 nonblack31, source audio17,
mixed34, duration155505, controls all1, dock thumbnail1, generated preview
captured/cache/audio1, metadata/reorder1, YouTube natural EOF and automatic
advance back to TikTok1, queue edit/next/stop1, source released; scene weak
ref not expired at measurement (existing harness boundary). No MP4s left
in isolated TMPDIR. Does not prove TikTok natural EOF or mid-download
cancellation, broader post coverage, Windows file-handle cleanup or
crash cleanup. Owner requested clean handoff: docs updated, standalone
test MP4s removed, logs retained, local commit. No install or push requested.

## README organization and installation checkpoint
Owner requested installation of 883d53a, then README cleanup. Installed the
verified Linux module atomically into the existing OBS 32 plugin directory;
previous binary preserved in build/installed-backups/20261124-223846-pre-tiktok.
Installed SHA-256 82a95b5607c3b6c0128afb36b9e8d81f92971108439ad65d41c2a9582e809499;
runtime 2026.11.23 retained; OBS was closed. All nine tests passed.
Reorganized README into a user-facing overview with the mixed-provider
matrix, quick start, collections, installation and qualification boundaries.
Moved detailed instructions to docs/{build-install,providers,playback,
websocket,architecture}.md, retaining the historical screenshot with its
explicit older-build caption. Confirmed merged baseline a1a7f0d passed
all eight OBS 32/33 hosted jobs (run 45542976014); newer TikTok branch
has not run that matrix. Updated related CI/runtime/release notes.
Checked relative file links, heading anchors and README link regression.
Documentation-only local checkpoint; no further install or publication.

## Current dock screenshots
Captured installed 883d53a video and audio docks with mixed-provider
queues in separate disposable OBS 32.2/Xvfb profiles. Resolved inherited
profile location overrides to use the built-in Yami dark theme; actual
media and native control icons visible. Both capture processes exited 0.
Selected visually inspected dock-only images (410x530), optimized PNGs
with no profile data or raw logs included. Video queue scrolls normally.
README now shows both source modes. Owner requested branch push; added
feature/tiktok-video to the existing CI branch triggers for qualification.

## Shared CI pilot
Owner wants consistent CI across OBS plugins and downloadable test builds.
Fetched merged master 2fbb807 (PR #4); created ci/shared-plugin-build from
that commit. Local shared project ~/loam/obs-plugin-ci contains the
reusable eight-job build matrix, contract tests, and adoption plan.
Streaming Media temporarily calls the identical local workflow until the
shared project is published and the remote workflow reference qualified.
Caller verifiers remain unchanged apart from Linux archive name
normalization and summary text; native/SDK-specific qualification stays
in place. Only exact verified archive and SHA256SUMS uploaded, 14-day
retention, no release. Red/green contract tests 3/3, native verifier 7/7,
README test 1/1; actual previous verified Linux archive passed handoff.
Hosted upload and central invocation pending. No other plugins modified.

Shared CI published as https://github.com/myrqyry/obs-plugin-ci (public
because public caller repositories cannot call private shared workflows).
Caller now pins immutable db6c0a2495456274ecf91f18fc83dd64dc6d29e8; the
identical temporary local workflow has been removed. Push the pilot
branch to qualify cross-repository invocation and all eight artifacts.
Do not migrate unrelated plugins or merge until that run is verified.

Owner requested public name streaming-media-source. Pin shared CI
197937941f13cd2adabd302a19691b44b62b2032 and set package-name independently
of module name. Shared regressions 4/4 passed, prior hosted matrix 8/8
with eight artifacts confirmed through API. No module, source ID, install
directory or local checkout rename. New hosted names pending qualification.

## 2026-11-25 pause/resume control regression
Owner requested video resume fix. Existing smoke only asserted audio after resume; added focused SMOKE_RESUME_ONLY mode with luma frame hashes, actual dock rapid pause/play, external pause then dock resume, seek/resume, source teardown, optional SMOKE_HW. First observed zero nonblack changed frames after seeking to 10s in configured long video; cache-reset candidate failed the same test and was discarded. Corrected seek target to previously playing region and checked all output hashes; original binary passed dynamic reference HLS video and configured combined VOD with HW requested, so generalized native decoder freeze not established. Real dock bug: cached polling state plus asynchronous libobs parent/child transport queues can send Pause twice for rapid Pause/Play. RED actual dock headless fixture failed immediate pause feedback. GREEN pending per-source intent, immediate icon/tooltip/accessibility feedback, live decoder state on click, bounded reconciliation (250 ms acknowledgement grace, 2s expiry), clear on source switch and stop/retry/next. 9/9 CTests. Focused isolated native smoke on public moving HLS reference and configured VOD with HW requested both exit 0: plain pause/resume changed video, rapid dock pair advanced picture/audio/time, external pause/dock resume, seek/resume changed video, source teardown released. No decoder/cache hack, provider scope change, runtime update or extra production capture. Not tested long pause, network reconnect during pause, OBS restart-position persistence or other providers/platforms for this fix. Existing live OBS untouched; atomic binary-only install, old binary backed up. Local fix/media-resume-controls branch based on checked-out CI pilot HEAD 875f6b1 preserves pilot branch; no push.

## 2026-11-25: resume saved media when OBS reopens

User requested resuming the same spot after closing OBS. Default-on
source property resume_on_startup, both video/audio modes. Native
obs_source_info.save serializes a versioned UUID+selected-URL digest
bound bookmark (last observed confirmed position and transport intent).
Read only on initial source creation; reject stale/corrupt/mismatched
bookmarks and preserve queue through existing OBS settings. Explicit
Stop and natural end save stopped state. Initial activation preserves
restoration, later activation respects restart preference. Fresh
resolution and existing VOD resume gate/segment seeking; live reconnect
instead of seek. Paused restoration waits for stable native decoder
clock; no new decoder, download, background checkpoint writer or
persisted signed URL. Native scene save only: independent 10-second
crash journal not implemented. Provider seek precision is approximate.
RED missing bookmark helper; first real video restart found transient
clock after native PAUSED notification, fixed acknowledgement settling.
Final 10/10 CTests /tmp/sms-restart-final-ctest2.log.
Final isolated real libobs video process chain
/tmp/sms-restart-final.Zshn5K: saved paused 3233ms, restored paused
4066ms and stable, actual video/audio resumed, stopped reload stayed
stopped, queue intact. Audio process chain
/tmp/sms-restart-audio.qGK0nE: saved playing 3111ms, reopened actual
mixer audio at 4086ms, queue preserved. Each exit 0. Shared module
compiled; not an actual full GUI close/relaunch, not independently
qualified for other providers, live restoration or long-distance seeks.
Docs updated. Local checkpoint on fix/media-resume-controls. No install,
push or production OBS restart.

## 2026-11-26 branch reconciliation
Fetched all seven remote branches. Native CI, Twitch, audio and TikTok
feature heads were already ancestors of master. PR #5 merged the earlier
CI tip, leaving 875f6b1 (public archive names) plus two resume-control
commits outside master. Merged the resume branch as a real merge, retaining
all three commits; its source/tests/CMake are byte-identical to the proven
resume branch. Public-name run 45566510651 passed and uploaded eight correctly
named OBS 32/33 artifacts. Raised shared CI minimum to 10 tests. Fresh local
Release build against installed libobs SDK, 10/10 CTests, README/verifier
checks, module-only staged payload and both install layouts passed. Prior
isolated video/audio restart logs confirmed; no fresh network smoke or OBS GUI
restart. No release, installation, branch deletion, or history rewrite.

## 2026-11-26 native CI report gate correction
Hosted run 45914645113 at 708c128 compiled and passed all 10 CTests on all
eight jobs; Linux OBS 32/33 uploaded both archives. The six Windows/macOS
jobs rejected passing JUnit reports because verify-native.py still required
exactly nine cases. Reproduced the missing report-validation contract red,
then added a shared MINIMUM_TESTS/--minimum-tests threshold (default 10),
retaining skip/failure/error rejection and permitting extra passing cases.
Eight Python verifier tests pass, including minimum/extra/bad-report cases;
real local 10-case CTest JUnit accepted. No plugin runtime changes. New
hosted run must qualify native packaging; no installation or release.

## 2026-11-29 initial extractor recovery and private diagnostics
Production log showed three initial yt-dlp resolution failures; raw cause
unknown because old code discarded stderr. Installed bundled yt-dlp
2026.11.23 and Deno 2.9.8 resolved the saved video later; exact installed
module passed real playback/resume smoke. Older system extractor reported
challenge errors. RED isolated extractor wrapper failed once with 503 and
old plugin remained ERROR, zero decoded frames/audio. Fixed classification
returns only fixed messages, bounded 64KiB stderr tail, no raw text; initial
transient/unknown extractor failures reuse existing two-retry budget and
startup restore intent. Rate-limit/access/private/missing engine failures
do not auto-retry. GREEN 10/10 CTests, four isolated libobs scenarios:
real video/audio after injected 503, budget exhaustion (three invocations),
429 (one), auto_recover disabled (one); no synthetic secret in logs. Real
pause/resume/seek/teardown passed after injected failure. Evidence
/tmp/sm-retry-suite.log, /tmp/sm-retry-native-final.log and its evidence
directory, /tmp/sm-initial-retry.*. No real provider outage was induced.
Installed exact tested module atomically; backup /home/myrqyry/loam/obs-streaming-media/build/initial-recovery-backup.HAjXy7. Runtime,
scene settings and existing OBS processes unchanged. No push/restart.
Only Linux YouTube path exercised; other providers/platforms not newly
qualified. Local branch was one README-only commit behind origin/master.

## 2026-11-30 Command-source-inspired native interoperability

Shared bounded subprocess runner now owns resolver and runtime version
checks. Real child tests exercise fast-exit oversized output, stderr tail,
nonzero exit, deadline, cancellation and failed launch. RED missing runner;
GREEN full local build and 11/11 CTests. Real isolated YouTube smoke passed
playback, control, queue edit, next playback, stop preservation and teardown
after runner integration. No signed URL logging added.
Local v1 source action discovery and admission expose three fixed actions
through libobs source procs; no new remote requests. Native smoke RED
discovered=0, GREEN discovered=1 count=3 invalid=1 on=1 off=1, exit 0.
Full 11/11 CTests on final module. No production install or push. Remaining:
OS-level process-tree containment, shared consumer qualification, other
platforms and full result/event protocol.

## 2026-11-30 — Audio handoff duration budget and health
Bound the existing 16-packet preallocated queue to 250 ms of queued PCM
(excluding one in-flight packet), using each packet's actual sample rate;
evict oldest packets on overflow, reject oversized or null input, and clear
duration on generation reset. No callback-to-parent lock inversion or new
consumer thread. Lifetime overflow count and approximate queued duration
are available via optional streaming_media_audio_health_v1 and dock status
tooltip. Regression with a deliberately blocked consumer failed on the old
queue then passed (only latest two 100 ms packets retained). Native build
and 11/11 CTests passed. Isolated real libobs/Qt smoke with SMOKE_AUDIO_HEALTH=1
confirmed registered procedure, empty-source zero counters and actual dock
tooltip, exit 0. No live-stream playback stress or cross-platform test in
this checkpoint; no production install or push.

## 2026-11-30 — NOALBS-inspired playback health

Added independent local source-scoped playback health v1 snapshot and existing
dock tooltip integration. No NOALBS runtime or copied source, no network
polling, external action or new automatic recovery policy. Five-second
previously advancing VOD clock stall evidence, two-second freshness limit,
generation and seek serial validation, gap/phase/clock-reversal reset.
Live playback explicitly unverified; no network bitrate, RTT or loss claims.
Deterministic recovery-test RED missing interface then GREEN; final full
build and 11/11 CTests. Isolated actual YouTube HLS/libobs/Qt playback smoke
passed twice: playing=1 tooltip=1 paused=1 stable=1 resumed=1 idle=1;
final log /tmp/sm-playback-health-native-final.log (may contain signed FFmpeg
URLs, redact before sharing). No real network outage induced or live/audio
provider path newly qualified. No production install/push. Next: consume
fresh health in Unscene/Aftermarket, qualify recovery state under injected
decoder faults, design opt-in failover separately from playback health.

## 2026-11-30 — Daydream-inspired VOD startup watchdog evidence

Distinguish a decoder reporting PLAYING without confirmed VOD clock
advancement for ten continuous seconds (`startup_stalled`) from the
existing five-second previously advancing clock stall. Explicit live-session
exclusion, reset on discontinuity/seek/generation/gap/pause; no new retry
or scene-switch behavior, no invented progress age. Existing v1 source
proc and tooltip expose the additional string phase. Regression RED
"never advancing decoder is diagnosed"; GREEN native build and 11/11
CTests. Actual isolated libobs/Qt public YouTube playback-health smoke:
playing=1 tooltip=1 paused=1 stable=1 resumed=1 idle=1, exit 0.
Evidence /tmp/sm-daydream.lHVPDH/log (private, may include signed URLs).
Startup stall itself exercised by deterministic observations, not an
injected real decoder fault. No production install, restart, or push.

## 2026-11-30 — Opt-in VOD clock recovery

Connected clock_stalled/startup_stalled to existing bounded recovery via
default-off recover_clock_stalls property, requiring auto_recover. Excludes
live, paused, superseded epoch/seek, queued actions, pending segment seeks
and resume gate. Exhausted or disabled budget leaves diagnosis without
tearing down the decoder. RED missing policy function, GREEN full build
and 11/11 CTests. Test-only Linux LD_PRELOAD clock injection on actual
YouTube HLS child; mixed audio and real decoded video before fault, default
diagnosis without retry, opt-in one retry and actual position/audio
restoration, pause/stop. CLOCK_FAULT 5/5, PLAYBACK_HEALTH 6/6, exit 0.
Evidence /tmp/sm-clock-fault.log (may include signed URLs).
Startup stall recovery policy tested deterministically; live network
outages and actual frozen decoder not qualified. No install or push.

## 2026-12-03 — Hosted notice-payload regression

Actual hosted run 46664104351 at 758661f: both Linux legs failed
after successful build/test/install, both Windows legs explicitly
rejected MINGCUTE-LICENSE.txt and MINGCUTE-NOTICE.md, all four macOS
legs passed but CMake omitted those new resources from the bundles.
Root cause: new icon attribution was installed on Linux/Windows
without updating the exact package allowlist or macOS resource list.
Shared one exact notice inventory/byte check across Linux and native
verifiers, require regular nonsymlink files, add the two notice
resources to macOS CMake bundles. No relaxation of unexpected-file
rejection, no runtime change, no SDK pin change.
RED layout regression for all eight target/version combinations;
GREEN 9 native verifier tests including missing/altered/extra notice
rejection, README tests and bash syntax. Actual full Linux verifier
with explicit retained OBS32.2.0 SDK bytes and verified pinned
websocket header: 12/12 CTests, five files, ELF dependency check,
package checksum and extraction pass. The older SDK cache receipt
is not currently valid (package DB drift); this is an explicit SDK
test only. Native Windows/macOS execution remains pending; layout
tests are synthetic and macOS architecture tools mocked. Actions
enabled, recent jobs ran actual steps; current spending eligibility
not independently established. No push, install or production
workflow migration. Prepare one Linux OBS32 hosted pilot with new
shared native profile before opting into a caller adapter.

## 2026-12-04 — Qualification pilot PR #6 review

At 177dfac, hosted build 47266428922 passed all eight Linux, Windows,
and macOS target/version jobs including native package verification and
artifact upload. Isolated Linux OBS32 pilot 47264390198 passed its plan,
native build/test/package verification and verified artifact upload.
These results apply to that commit, not later review fixes; no runtime
playback qualification or production workflow migration is implied.

Kilo review: reuse NOTICE_SOURCES for fixtures while independently
asserting all four required notice names. Preserve the directory-symlink
guard: pathlib is_dir follows links. Added a regression which passes
with the guard and fails when the proposed removal is applied in memory.
Missing repository notice now has a distinct RuntimeError diagnostic
(RED reproduced FileNotFoundError, GREEN verified); update stale draft
header to describe branch-only pilot. No runtime or SDK changes.
Local 11/11 native verifier tests, README checker test and link check,
shell syntax and diff check passed. Main checkout has identical C++
sources/test/CMake inputs; its existing build refreshed and CTest 12/12
passed. Local master and unrelated working files were not edited.

Follow-up: SafeShip pre-push rejected the standard unittest patch imports
in the verifier test file. Rather than disable the guard or conceal test
substitution, split portable native payload validation from mandatory
macOS host tools; production verify_stage still runs lipo and otool for
both supported macOS targets. Use an explicit source_root keyword for
isolated notice fixtures (production defaults to the repository root).
Reject unsupported native targets explicitly. RED missing portable
interfaces and unknown-target diagnostic; GREEN 12/12 verifier tests
including eight layout cases, README tests/link check, shell syntax
and diff check. Windows uses full verify_stage on PE header fixtures;
macOS layout tests exercise the real portable validator, not host
architecture tools. No native runtime source or production CI changes.

## 2026-12-04 — PR #8 reconciliation

Master moved through PRs #6/#7 after migration candidate d7e6562.
Merge current master into the qualification branch only; supersede the
branch-only pilot workflow files, keep the shared full matrix, retain
fail-closed guards and portable notice inventory, missing source notice,
and directory symlink regressions. No runtime source changes. Previous
run 47476415439 had 6/8 plugin legs passing, 2 pending at check.

## 2026-12-07 — First-run engine checklist (suite UX audit FP-03 partial)

Fast-forwarded master to existing origin/master ce7c0c9 before editing.
The real dock exposes a missing-engine manual checklist directly under
the source selector, with independent executable-presence status,
setup guide, runtime folder, recheck and Done. Available on demand from
the engine menu even with an existing system engine. Existing complete
bundle/manual/system precedence, verified updater and permissions
requirements unchanged. No automatic binary downloads, copying, chmod,
network fetch or source creation introduced. RED actual Qt test failed
on missing setup controls; GREEN full existing build and 12/12 CTests,
including real widget actions with empty, partial and complete disposable
manual file pair. Fixture files establish discovery, not executable
authenticity or playback. No new provider playback, native Windows/macOS
runtime, live installation or remote publication. Remaining FP-03:
verified guided provisioning and existing-file import; FP-04: direct
source creation with appropriate scene/undo/live safeguards. Workspace
continuation: ../.meristem/obs-suite-ux-audit-2026-12-07.md.

## 2026-12-07 — Create media/audio from dock (suite UX audit FP-04 partial)

Add source menu creates an empty Streaming Media or Streaming Audio source
in the current scene (Studio Mode preview), assigns unique names, selects
the new UUID immediately and focuses URL input. Empty picker discovers
external additions on existing 250 ms visible refresh; populated picker
continues existing one-second discovery. Missing scene gives inline notice.
Streaming/recording requires default-No confirmation; changed/removed
destination or shutdown during confirmation refuses. No native undo entry;
tooltip and docs explain manual removal. No automatic playback.
RED missing factory/action contract, then existing transport regression
detected placeholder selection change; fixed fallback selection.
GREEN native build, 12/12 CTests: actual Qt actions with libobs scenes,
missing scene, unique naming, both types, live decline/approve and
changed destination. SMOKE_DOCK_CREATE=1 actual module + FFmpeg in Xvfb:
empty=1 video=1 audio=1, exit 0, both parents/children destroyed. Smoke
uses injected scene and output status; actual frontend Studio Mode and
live stream behavior remain unqualified, no production install or push.
FP-04 native undo and full cross-suite reconciliation remain.

## 2026-12-07 — scoped extractor proxy
Commit d43415e: opt-in STREAMING_MEDIA_EXTRACTOR_PROXY (HTTP/SOCKS5/SOCKS5H).
Applies only to yt-dlp children; rejects malformed settings before launch,
preserves default inherited environment, never stores proxy credentials in
scene settings/argv, classifies 407 separately. Qt probes, thumbnails,
runtime updates and FFmpeg are not tunneled by this feature. No proxy daemon.
RED/GREEN runner and diagnostic regressions; full 12/12 CTest on ext4 temp
fixtures, native plugin and optional core compiled on Windows NVMe. NTFS
permission fixture cannot remove executability, so CTest used /tmp. Isolated
loaded OBS module reached local rejecting HTTP CONNECT and SOCKS5H servers
(8 connects each, both terminal safe diagnostics, exit 0). Real default
YouTube smoke: 1920x1080, 26 nonblack frames, 40 source/43 mixed audio blocks,
pause/seek/resume passed, queue auto-next and edit passed, exit 0.
Concurrent uncommitted core queue-control changes were present during build
and deliberately excluded from this commit. No real successful tunneled
playback or cross-platform runtime qualification, no install or push.

## 2026-12-07 — direct playback proxy
Opt-in STREAMING_MEDIA_HTTP_PROXY selects a credential-free HTTP CONNECT
route for yt-dlp, Qt rendition probes and FFmpeg direct input. Rejects
nonempty no_proxy/NO_PROXY (actual FFmpeg bypass reproduced), conflicting
extractor settings, credentials and unsupported schemes. Pinned direct
MP4/M4A, WebM or MP3 demuxers only; default path unchanged. Existing
bounded TikTok download remains local playback. Initial adaptive HLS smoke
decoded 1080p but had zero decoder CONNECTs: independent ffprobe local
playlist fixture reproduced nested segment bypass. HLS excluded before
selection; no unqualified fallback. Real public YouTube video had no
reachable direct combined format and stopped with explicit error.
Actual isolated OBS YouTube dedicated audio passed twice, latest 38 source
and 40 mixed audio blocks, pause/seek/resume and source teardown passed;
relay recorded 2 decoder CONNECTs and 5,557,056 received decoder bytes,
2 other rendition connections. All 12 CTest passed; both native modules
built on Windows NVMe, private/permission-sensitive fixtures on ext4.
No HLS or direct video success claim, no authenticated decoder proxy,
no host-wide traffic isolation, no installation or push.

## 2026-12-07 — finite adaptive YouTube HLS through HTTP proxy
Experimental HTTP proxy mode accepts only exact IPv4 loopback bypass
(no_proxy=127.0.0.1, uppercase either unset or identical). No process
environment changes. Initial local-file HLS loses proxy options in
FFmpeg 6.1; independent nested HTTP master/variant fixture observed two
loopback playlist requests and one remote CONNECT. Dedicated Qt listener
serves bounded immutable in-memory manifests on an ephemeral IPv4 port,
using random generation tokens, weak registry and source leases; no media
relay/files, no worker-thread network waits on video tick. Existing finite
YouTube playlist validation retained, direct demuxer fallback pinned.
Other HLS providers/live/audio HLS remain unqualified; direct audio and
bounded TikTok routes unchanged. Server unit tests validate paths,
methods, size bounds and lease revocation. Both module variants built
on Windows NVMe; 13/13 CTest passed with ext4 permission-sensitive fixtures.
Real isolated OBS YouTube adaptive playback: 1920x1080, 27 nonblack frames,
41 source/44 mixed audio blocks, pause/seek/resume and teardown passed;
12 decoder CONNECTs, 15,972,522 received decoder bytes. Direct audio
recheck passed with 40 source/41 mixed audio blocks, 2 decoder CONNECTs,
5,945,473 received decoder bytes and controls/teardown. No host-wide
traffic isolation, no cross-platform runtime qualification, no install
or push. Existing unrelated untracked cache preserved.

## 2026-12-07 — Sampled decoder buffering diagnostics

Kodi-inspired evidence-first playback diagnostics, not a second network cache. Current decoder epoch/seek serial counters count sampled buffering episodes, only time bracketed by consecutive BUFFERING observations <=2s apart, no invented time across a gap, pause or seek. New optional native `streaming_media_buffering_health_v1` proc in both variants; existing v1 playback health unchanged. Dock shows current observed duration, totals in tooltip and visible startup/clock stall/recovery label. Recovery policy and FFmpeg buffer settings unchanged. RED missing snapshot fields, GREEN recovery unit tests and 13/13 full CTests; both regular/core built with existing incremental ext4 build (no extra runtime copies). Isolated native public YouTube VOD HLS with actual video/mixed audio: injected private child state BUFFER_FAULT ready/observed/visible/cleared all 1; PLAYBACK_HEALTH playing/tooltip/paused/stable/resumed/idle all 1, exit 0. Synthetic decoder report, no real outage/throughput benchmark; core variant compiled but new proc not independently exercised through Broadcast UI. Logs /tmp/sm-buffer-{red,green,build,ctest,native}.log; raw native FFmpeg diagnostic log may contain signed temporary URLs, never publish it. No install or push: production binary predates several unrelated accumulated commits, full production replacement needs broader qualification.

Follow-up: exact staged installed-layout module passed real public YouTube
video/audio, injected buffering and pause/resume/stop. Full isolated Soma
frontend provider suite (including actual Browser Source) passed, including
actual idle Streaming Media diagnostic read in Soma and captured JSON.
Both modules installed locally via atomic binary replacement, rollback
preserved; existing media runtime unchanged, missing license notices added.
No push or forced restart. Active buffering in Soma GUI not separately tested.

## 2026-12-11 — Shared weighted audio handoff

AudioHandoff adapts starter weighted-handoff.hpp
(9dd74602b6aac537ec6889e492248fa262c53a97, GPL-2.0-or-later).
Preserve try-lock admission, 16 queued packets, 250000 microseconds,
8192 frames per packet, owned planar PCM, missing-channel silence,
seek generation filtering and lifetime overflow count. The worker
owns the in-flight item outside the queue lock and budget; close
wakes it and the owner joins it. Reset drops queued items, not
an in-flight delivery; the existing source-level epoch check remains.
No hard realtime or absolute latency guarantee is implied.

Rebuilt configured module and audio-handoff test; 13/13 configured
CTest cases passed. The extended blocked-sink regression independently
exercises count saturation (newest sixteen retained), duration
saturation, zero-fill, reset, stale generations and stop. Other
unrelated test executables not rebuilt. No live network playback
qualification, installation or push.

## Audit checkpoint — 3a27f4a
Reconciled packed audit against 5a91e69. RED actual thumbnail worker completion rejected fixed YouTube mqdefault URL when extractor metadata reported maxresdefault; GREEN shared request/completion URL selection, stale provider result rejected and generated frame priority retained. RED real Core ABI 2 source external queue/autoplay update never published; GREEN applied deferred update publishes snapshot, checked append applied and exact revisions, rejected URL and clear reflected without provider network. VodProgress mutex guards all state; overflow-safe seek tolerance verified, three concurrent threads stress 100k iterations each. Rebuilt standalone/Core and all configured CTest targets, final 14/14 pass, UBSan pass. TSan instrumented binary could not execute (unexpected memory mapping); no privileges changed and no race-free runtime guarantee. Provider metadata JS runtime ambiguity left unchanged, not reproduced. Core harness uses matching Linux libobs and FFmpeg module under Xvfb, no live provider playback. Existing untracked repomix-output.txt and .github/scripts/__pycache__/ preserved. No install/push. Logs /tmp/sm-audit-{green-build,green,final}.log and /tmp/sm-{core-red,thumbnail-red,progress-red,progress-tsan-green}.log.

## Enhancement Wave 1 — E-31 (8cd2a42)
Source catalog Pasted text(20261212-033654).txt ranks E-21, E-01, E-22, E-31, E-61, E-02, E-23, E-32, E-41, E-71; Wave 1 E-31/E-32/E-21/E-61. RED bounded runner killed parent but short-lived grandchild wrote survival marker. GREEN verified own POSIX process group, kill while leader owned and verified; shared by runner, dock imports/provider metadata, TikTok download; cancel, timeout and direct QProcess descendants tested. Full standalone/Core build and 14/14 CTest passed. Windows Job Objects pending, macOS unqualified; no claim after leader exit/crash or escaped descendants. Logs /tmp/sm-tree-{red,green}.log and /tmp/sm-wave1-tree-{build,ctest}.log. Next E-32 requires owned private temp root and lifetime locks, not prefix-only deletion; E-21 requires immutable validated manifest+route identity retained only for matching indexed session, worker slicing and explicit full-resolve fallback; E-61 requires typed terminal-item classification, not generic retryResolution=false (also includes engine/proxy failure), bounded skip and manual intent precedence. Remaining waves E-01/E-02/E-22 then E-41/E-23/E-71. No live provider smoke, installation or push.

## Enhancement Wave 1 — E-32 (b9d891a)
New POSIX per-uid private root with marked manifest/clip directories and flock lifetime leases, retained through decoder retirement. Startup sweep bounded 64 directories and 256 recognized files per candidate; checks same-user/private root, regular single-link files, marker, lock and age. Conservative 3600s threshold, not catalog 5min; legacy/fallback/unrecognized/symlink directories untouched. Real subprocess _exit fixtures with aged manifest/MP4 reclaimed; actual second process aged lease survives; fresh, unmarked, unknown, symlink and normal cleanup tested. Both modules rebuilt, 15/15 final CTest. Logs /tmp/sm-owned-temp-{red,build,full-build,full-ctest,final-build,final-ctest}.log. Windows fallback normal cleanup, macOS untested, no guarantee for escaped extractor descendants, no live TikTok crash smoke. Next E-21 indexed manifest cache with route/session/expiry validation and fresh fallback; E-61 typed skip eligibility. No install/push.

## Enhancement Wave 1 — E-21 (6b01d31)
Retain immutable full validated indexed manifest per active source, exact requested URL/height/source-kind/proxy-environment digest, monotonic 60s TTL, explicit HTTP playback proxy excluded. Manual indexed seek worker slices original and probes map+first media segment with shared 3s deadline; misses use fresh extractor, age/route rechecked before handoff, cached opening error permits one fresh fallback with manual commands prioritized. Stop/load/recovery invalidate cache, no TTL renewal on hit. Linux real isolated Twitch fMP4 2931942986 using installed bundled Deno, SMOKE_TWITCH_VOD=1 SMOKE_RESUME_ONLY=1, actual 1920x1080 video/mixer audio, pause/resume, seek to 120s cache hit, resumed changed pixels and audio at 120.368s, teardown, exit 0, one logged extractor invocation. Raw log /tmp/sm-indexed-native.cdlD1m/native.log may contain signed URLs; do not publish. Both modules rebuilt, final 16/16 CTest including forward/backward, age/identity/route/failed probe and Kick TS/SoundCloud fMP4 deterministic fixtures. Native cache-opening fallback not fault-injected; no new Kick/SoundCloud or Windows/macOS live qualification or measured latency comparison. Logs /tmp/sm-indexed-{full-build,full-ctest,final-build,final-ctest}.log. Next E-61 typed terminal-item skip policy, opt-in bounded chain/manual intent precedence. No install/push.

## Enhancement Wave 1 — E-61 (64294ae)
Separate typed item failure from generic retryability; strict error-line private/uploader-removed classification, infrastructure/auth/HTTP diagnostics take precedence, ambiguous unavailable remains non-skippable. Opt-in skip_unavailable source property false by default, requires auto_advance. One-shot epoch/URL failure ticket on video tick, manual commands/pause/stop precedence, max three consecutive skips, duplicate next stops, confirmed playback/manual selection resets budget. Deferred automatic continuation tagged with epoch. RED native Core fixture explicit item failed to advance; classifier missing type then stricter RED generic private metadata warning erroneously eligible; GREEN final real libobs source/worker/queue fixture with local synthetic executable covers default off, auto advance off, ambiguous failure, private then HTTP 503 preserving rest, three cap, manual Next resets, duplicate, Pause/Stop during resolution. Full standalone/Core build and 16/16 CTest final passed. Logs /tmp/sm-skip-{red-core,green,final-ctest,specific-red,qualified-build,qualified-ctest}.log. No live unavailable-item diagnostic qualification, exhaustive transport race test or standalone UI interaction qualification. Wave 1 functional implementation checkpoint complete on Linux, platform/real-failure limitations remain as recorded. Next Wave 2 E-01/E-02/E-22; recover exact catalog before implementation. No install/push.

## Enhancement Wave 2 — E-01 (132ff61)
Recovered exact enhancement catalog Pasted text(20261212-033654).txt. RED platform asset fixtures lacked platform selection. GREEN exact stable Linux x64/Windows x64/macOS Intel+ARM64 assets, native executable suffix, same SHA/size/official URL/version-launch/atomic activation, complete manual pairs use separate manual-updates root, original Deno retained, system tools untouched, original rollback label and updated status. Native filesystem/asset parser tests and real Qt dock manual eligibility/status/rollback fixtures. Both modules rebuilt; final 16/16 CTest. Real isolated Linux dock update using symlinked original pair, official yt-dlp 2026.12.06 downloaded and version-launched, second check no-op, rollback User-installed engine, destruction during check passed, exit 0; temporary override directory removed. Installed runtime unchanged. Logs /tmp/sm-platform-update-{red,green-build,full-build,full-ctest,native,final-ctest}.log. Windows/macOS compiled/executed on actual hosts not yet qualified. No automatic Deno/first-run provisioning, no OS security bypass. Next E-02 shuffle/repeat modes and E-22 opt-in bounded lookahead; retain Wave 1 caveats. No install/push.

## Enhancement Wave 2 — E-02 (52f8451)
Catalog E-02: repeat_mode persisted 0 off/1 one/2 queue, explicit one-shot Fisher-Yates shuffle via QRandomGenerator. Natural-next helper transactional rotation pop before append, 100 item and 100000 serialized char budgets, repeat one independent of Auto advance, repeat queue requires Auto advance and loops sole current item; default off, no repeat on failure. Local repeat/shuffle commands, additive Core checked shuffle with unchanged snapshot schema, labelled Shuffle button and repeat combo instead of unavailable vendored icons, OBS property. Natural EOF checks current generation/finished/pause/URL and deferred cross-item continuation; exhaustive concurrency not qualified. RED queue tests missing mode/shuffle contract; GREEN both builds and final 16/16 CTest including full capacity, multiset, Core persisted mode and manual next bypass/repeat failure preservation. Actual isolated Linux Twitch smoke SMOKE_REPEAT=1 SMOKE_NO_RECOVERY=1: progressive clip HyperWimpyCourgetteLitty-FgZ8Z7UWKlWBjo2e 60.012s, two natural ends, replay same clip, rotate to indexed VOD 2931942986, changing video and mixer audio, dock Shuffle click + repeat combo activation, Stop preserved queue, teardown released, exit 0. REPEAT_SMOKE shuffle=1 one=1 queue=1 stop=1 starts=2 ends=2 pass=1. Logs /tmp/sm-repeat-{red,build,ctest,final-build,final-ctest}.log and /tmp/sm-repeat-native.msysml/native.log (may contain signed URLs, do not publish). Native audio-only repeat and other platforms unqualified. Next E-22 bounded opt-in lookahead; recover exact catalog and account for repeat/queue edits. No install/push.

## Enhancement Wave 2 — E-22 (a53064c)
Single existing resolver worker, foreground priority, opt-in prefetch_next default off, final 20s of confirmed finite playback >30s, one slot, 12s speculative deadline, 60s TTL, generation/URL/quality/hw/speed/buffer/source-kind/route digest/runtime paths, direct-route finite only, excludes repeat one/live/channel/TikTok and explicit playback proxy. Speculative token invalidation on queue commands/settings/seek/pause/cancel; only natural cross-item continuation consumes ready matching result; route/runtime rechecked at decoder handoff; fresh ordinary fallback for misses and one fresh resolve for early opening failure/15s startup deadline. Runtime identity path-based, no guarantee for in-place binary changes or arbitrary network changes. RED missing helper; GREEN both modules rebuilt and final 17/17 CTest. Native Linux paired smoke same Twitch clip 60.012s -> indexed VOD 2931942986, seek to final 18s, actual media-ended -> media-started 4674ms disabled / 1565ms enabled, both video/mixed audio and Stop/teardown pass, exit 0; enabled log ready then reused, no third extractor. 66.5% lower in one pair, target <1500ms missed by 65ms, not gapless. Logs /tmp/sm-lookahead-{red,green-build,full-build,full-ctest,native-build,final-ctest}.log and /tmp/sm-lookahead-native.Tc2ZfC/native-{0,1}.log (may contain signed URLs, do not publish). No additional live provider, audio-only, Windows/macOS, native fallback fault injection or exhaustive cancellation race qualification. Wave 2 implementation checkpoint complete, latency target and caveats remain. Next Wave 3 E-41 provider registry, E-23 source snapshot, E-71 WebSocket scope; recover original catalog and avoid expanding existing remote trust boundary. No install/push.

## Enhancement Wave 3 — E-41 (5292231, 3a67def)
Recovered E-41 catalog. Immutable six-provider ProviderSpec table centralizes canonicalization, identity, extractor name/key, audio-only classification, media/thumbnail policies and labels. Existing format and HLS strategies retained, YouTube video-ID and original queue spelling preserved. Captured baseline 19 representative route outputs and 1568 host decisions before refactor, candidate byte-identical, permanent semantic golden regression passes. Existing strict URL wrapper policies retained, no added providers or host scope. Separate lookahead fix corrects twitch:clip to existing twitch:clips; RED eligibility assertion then GREEN. Both standalone/Core rebuilt and final 18/18 CTest. Linux isolated native Twitch indexed VOD 2931942986 -> previously qualified clip, reused validated indexed snapshot for near-end seek, ready lookahead reused at natural EOF, actual video and mixed audio, Stop and teardown exit 0, media-ended -> media-started 766ms. Different media pair from earlier 4674/1565ms clip-to-VOD comparison; not universal latency proof. Logs /tmp/sm-provider-registry-{build,full-build,ctest,test-format}.log, /tmp/sm-provider-{baseline,candidate}.json, /tmp/sm-provider-clip-{red,build,ctest}.log, /tmp/sm-provider-registry-native.F9DKQA/native.log (may contain signed URLs, do not publish). No new non-Twitch live provider qualification, exhaustive arbitrary URL equivalence proof, runtime performance benchmark, or Windows/macOS verification. Next E-23 revision-gated coherent snapshot; retain legacy procs and selected-source identity. E-71 pending. No install/push.

## Enhancement Wave 3 — E-23 (cc272dc)
Catalog unified snapshot implemented as additive typed calldata streaming_media_snapshot_v1(seenRev, rev, full, static fields, live fields), not outer JSON. Applied URL/queue/autoplay/repeat captured in update under source mutex; compare static title/error/info/dimensions/setting values on read, globally monotonic module revision, no missed manual bump or new tick JSON serialization. Shared playback+buffering health sample, audio health separate, generation/seek serial crossing rev0 fallback. Dock caches static data per selected UUID, force full every16 polls, legacy fallback, still native state/time/duration and preview separately. Existing queue parser was already equality-gated; metadata parse avoided on unchanged receipt. Five regular procedures become one (80% fewer calls for those fields, not CPU measurement). RED real Core source missing proc; GREEN initial/unchanged/forced full, applied setting revision, error/current URL publication. Dock fixture calls=8 full=3 delta=4 legacy=1, stable bypass, metadata and health labels, invalid fallback and restore; legacy-only path retains transport tests. Both variants rebuilt and final 18/18 CTest. Isolated Linux actual Twitch indexed VOD 2931942986 SMOKE_RESUME_ONLY=1: video/mixed audio, plain resume, DOCK_RESUME pause_intent=1 resume_intent=1 advancing=1 external=1, cached seek, resumed changing video and teardown, exit0. Logs /tmp/sm-snapshot-{red-build,red,build,green,final-build,final-ctest}.log and /tmp/sm-snapshot-native.xnHvxE/native.log (may contain signed URLs; do not publish). Not globally atomic with separate OBS state/clock or audio callback, applied settings can lag deferred updates, no measured CPU/lock savings, cross-platform/exhaustive transport interleavings unqualified. Next E-71 expanded WebSocket scope, recover catalog; maintain opt-in and existing trust boundary. No install/push.

## Enhancement Wave 3 — E-71 (bfd2ec6)
Additive existing authenticated OBS vendor GetPlaybackHealth, ControlPlayback and ModifyQueue. Fixed transport actions; separate remote_controls default false AND existing remote_requests opt-in at admission and tick, no arbitrary load or new listener. Complete expectedItems array checked against serialized current queue before remove/move/clear; strict bounded indices, existing 64-command/256-receipt limits. Applied means source dispatch/mutation, not decoder success; busy for conflicting deferred selection in same batch. Core source proc shared, no Core network registration. RED Core missing moderation proc; GREEN default off, intake alone denied, controls alone denied, invalid/stale edits, reorder/remove, autoplay, Next/Stop and play/restart/pause dispatch with synthetic failing extractor. Both modules built; final 18/18 CTest. Actual authenticated disposable Linux OBS WebSocket test twice, final exit0 with all new and historical requests; fixture runtime intentionally fails, no provider request or real remote playback qualification. Logs /tmp/sm-remote-{red,green,build,vendor-build,ctest,final-build,final-ctest}.log and /tmp/sm-remote-final.x8xnAT/{client,obs}.log. Separate permission chosen to avoid silently broadening existing viewer-request consent. Generic OBS credentials already grant broad control; no new security boundary or exhaustive concurrent permission/transport qualification. All ten catalog items now implemented to recorded Linux scope, not all original performance/platform targets qualified. No install/push.

## Delivery qualification — ca63baf
Fresh Release build on Windows storage /media/myrqyry/Windows/AI-Storage/streaming-media-delivery.VtDAwZ/build, legacy OBS 32 local SDK, Core ON: 18/18 CTest. Exact shared engine d03a43a scripts archived from local committed pin; adapter 1/1, native caller 6/6, source export 1/1, link fixture 1/1 and README links pass. Both vendored header SHA-256 pins match. Initial local cache Deno archive SHA mismatch against 5a91e69 pin; original cache untouched. Fresh upstream Deno 2.9.9 archive size+SHA verified by prepare-runtime.py, yt-dlp 2026.11.23 verified, both version launches passed; rebuilt local bundled archive with verified runtime. Package checksum passes, 13 files byte-for-byte stage parity, no Core module or embedded RPATH/RUNPATH. Separate module-only actual shared caller stage passes and system-runtime CPack checksum passes. Isolated native playback from staged bundled module and verified runtime: Twitch indexed VOD 2931942986, actual 1920x1080 video/mixer audio, external/dock pause/resume, cached seek, teardown exit0. Evidence in delivery directory; raw playback log may contain signed URLs, not for publication. No install or push, hosted matrix/OBS33/Windows/macOS and redistribution review remain outstanding; no version bump. Previous local cache and user plugin unchanged.

## Local installation and license review — 235826c candidate
Installed verified legacy OBS32 stage with Deno 2.9.9 and yt-dlp 2026.11.23 while OBS closed. All 13 installed files hash-match stage and executable permissions verified; build ID 7a12027fdd7c96ce066e6d88005f2b6b5f8de80c. Backup verified byte-for-byte at /media/myrqyry/Windows/AI-Storage/obs-plugin-backups/streaming-media-20261211.4VKa4i/obs-streaming-media. Existing scene/config/managed runtime state unchanged, no launch/restart. Review confirmed four exact upstream notice matches (Mingcute ca98bb5 Apache2, yt-dlp 2026.11.23 Unlicense and standalone dependency notices, Deno v2.9.9 MIT), actual starter header blobs and SPDX GPL2-or-later, pinned websocket header checksum, Qt 6.4.2 linked modules. Keep GPL3-or-later; no license changes. Public module-only release still requires complete corresponding-source offer and exact dependency provenance, per-icon mapping/NOTICE review; bundled runtime additionally requires yt-dlp exact dependency/build source compliance and Deno transitive notices (official ZIP only deno). Technical review not legal clearance. docs/licensing.md and RELEASE_CHECKLIST.md updated, installed package retains original qualified notice files. No push or release.

## Licensing continuation — module-only source offer
All 11 embedded SVG literals match committed Colorway vendor files at 46e715980fd08484df29a9955e6e552e68c27714 and exact upstream optimized packages/svg/core-regular files at ca98bb55513a22ff0dab713aaf7870b512944653 after outer whitespace stripping. Upstream original assets/svg files differ (optimized by upstream); no geometry modification here. Complete upstream tree not truncated, no separate NOTICE file found. MINGCUTE-NOTICE.md now maps every role/path/original SHA and runtime adaptation. Local source-review at /media/myrqyry/Windows/AI-Storage/streaming-media-delivery.VtDAwZ/source-review contains actual ca63baf project archive, exact 98 exported files verified against Git blobs, pinned shared CI d03a43a archive, SHA256SUMS and SOURCE-REVIEW.json tying local packages/module to source/dependency identities and caveats. Found actual local libobs CMake package version 32.0.1 while runtime dpkg obs-studio 32.2.0-0obsproject1~noble, /usr/local libs and include symlink to system paths. Not exact pinned 32.2.0 SDK provenance; local tests still valid for observed stack, avoid public artifact. Qt package versions recorded. docs/licensing.md/RELEASE_CHECKLIST now describe exact hosted SDK pins/patches/Qt sources and remaining source-offer gate. Icon gap resolved; full dependency source offer requires actual hosted artifact, not yet complete. Existing local installed module unchanged; docs only, no new build/install/push/release.

## Licensing continuation — verified upstream sources
Both pinned OBS32.2.0/33.0.3 archives downloaded and exact shared CI SHA256 checked. OBS-deps July15 commit8683107a02300923abe4f293920f4b5edc8cb624 and Oct23 cbf0a3d8a0a34c07e822bda22a5f8214f91801d7 retrieved; all deps.qt recipe blobs match Git tree (19/20 including selected build/license files); both platforms use Qt6.11.1, October mac adds QTBUG-147602. Qt Base/SVG ZIP and tar.xz downloaded and checksums match both upstream recipe revisions. Eight archives rechecked, about160MiB, preserved /media/myrqyry/Windows/AI-Storage/streaming-media-delivery.VtDAwZ/source-review/upstream with receipts and SHA256SUMS. Committed third-party/hosted-source-pins.json and release docs; exact project export and link checks passed. Linux hosted Qt comes from actual Ubuntu24.04/26.04 source packages, not these Win/mac pins; additional linked dependencies and build inputs/actual hosted receipts still missing, full corresponding source not certified. No installed changes, build, push, draft or publication.

## Hosted qualification and Linux source retrieval
Run 48935652892 attempt1 exact 043167885e022a1cef9b45adc911cbf0c439adeb success, 8 native jobs and 4 engine jobs; Linux17 each from logs, Windows/macOS16 each receipt (130 total). All eight module-only artifact checksums passed, exact hosted source export99 files matched Git; no yt-dlp/Deno executables, four required notices equal Git bytes except Windows CRLF. Collect job skipped per workflow; local content/checksum audit, not independent native metadata collector. Windows storage delivery.VtDAwZ/hosted-48935652892 contains artifacts, Linux logs, local-artifact-review.json and linux-qt-sources/receipt.json; exact Launchpad noble qt6-base6.4.2+dfsg-21.1build5, qt6-svg6.4.2-4ubuntu3; resolute qt6-base6.10.2+dfsg-7, qt6-svg6.10.2-2, all four .dsc+orig+debian tar files downloaded and size/SHA verified against retrieved descriptors; no independent descriptor signature verification. Committed public-safe artifact/source review receipt, licensing/checklist update. Remaining complete transitive linked source/build inputs and maintained public source offer, bundled runtime separate, no native Win/mac playback qualification. Local installed plugin unchanged, no release/push of documentation checkpoint.

## Hosted direct linkage and source review archive
ELF readelf, PE objdump, Mach-O llvm-objdump static inspection of all eight hosted modules confirms same seven direct OBS/Qt libraries, other imports OS/compiler runtimes, no additional directly linked provider runtime. Both pinned WebSocket headers retrieved exact c29e8e hash. third-party/hosted-linkage-review.json records module hashes, direct imports, header pins and caveats. Portable local source-offer-review-0431678.tar under hosted-48935652892 on Windows storage includes exact hosted project source, pinned CI, 8 verified upstream source archives, 12 Linux source package files, two headers and three review receipts; payload hashes rechecked in archive. Not complete public corresponding source certification; remaining specific host transitive/build input scope, System Library review and maintained source availability. No publication, push, install or binary build; source-export/link checks pass.

## Hosted local installation
Installed exact hosted Linux x86_64 OBS32.2.0 module from run48935652892 commit0431678 after isolated actual Twitch indexed VOD playback smoke exit0 (1920x1080, source/mixed audio, plain/dock pause resume, external pause resume, seek, teardown). Replaced only five module/notice files, exact SHA256 bf0d983a061ca3095f49bfb6933aacb07908303f40b6502d8386e142a9301ef5; preserved remaining eight installed runtime files byte-for-byte. Verified rollback backup /media/myrqyry/Windows/AI-Storage/obs-plugin-backups/streaming-media-hosted.BxDInK/obs-streaming-media. OBS closed; no settings change or restart. Smoke evidence retained on Windows drive; raw logs may contain signed URLs. No release authorization or public binary publication.

## Selected rendition native playback qualification
Isolated rebuilt-module smoke with installed bundled yt-dlp 2026.11.23/Deno, public Twitch LofiGirl, requested maximum 1440: actual 1920x1080 video, 16 nonblack frames, 27 source/26 mixed audio observations, selected H.264/AAC 1080p reported 24 FPS, dimensions/cap matched, exit 0. Optional rendition-only smoke checks real decoded dimensions and audio plus expected codec when supplied. System yt-dlp 2026.10.26 source already requests AV1/H.265/H.264 and frame-rate metadata from Twitch; no second resolver dependency added. Actual enhanced HEVC/AV1/1440 stream and hardware decoding not qualified. Temporary private profile/raw log removed; bounded receipt retained at /tmp/twitcho-live-receipt.log. No install or push.

## 2026-12-13 — Seek activity presentation receipt

Read-only streaming_media_seek_activity_v1 active boolean. Admitted
direct seek 750ms hint, repeated requests renew; generation/reset and
clock backwards invalidate. Indexed seek pending/reopening gate also
reported; audio-only false. Existing playback ownership unchanged.
RED missing SeekActivity; GREEN recovery tests and native core rejected
idle seek. Full build and CTest 18/18. First real VOD test read too
early because libobs queues media_set_time; corrected to wait for
admission. Rebuilt native plugin played public Big Buck Bunny YouTube
VOD at 854x480, 25 nonblack, 41 source/44 mixed audio observations;
idle/admitted/clock settled/stop all passed, exit 0. No actual indexed
VOD seek or paused seek qualification; no decoder completion guarantee.
Private raw provider logs and Windows scratch removed. No install/push.

Cross-plugin follow-up: actual rebuilt HyperShader and Streaming Media
in the same isolated OBS VOD test; 854x480, 25 nonblack, 41 source and
43 mixed audio observations; SEEK_ACTIVITY all 1, SEEK_INTEROP
ready/active/cleared all 1, exit 0. Initial run module data path expanded
under isolated HOME, corrected to absolute checkout data. Optional
smoke env adds actual filter attach, receipt verification and removal.

## 2026-12-13 — Decoder-level chroma reconstruction

Original luma-guided normalized bilinear chroma interpolation; no
mpv CfL code copied. Explicit left/center siting, I420/NV12, even
progressive 8-bit SDR <=1920x1080. Independent local companion
generated from pinned OBS Git objects 523ddeec9c88e721130ee573f1a37b25e19f239e
without touching upstream checkout; own source type, stock default,
opt-in source recreation/collection reload, status receipt, audio-only
excluded, missing companion stock fallback. Actual decoded-frame
callback before OBS copy, bounded reusable scratch, no libobs cache
mutation; original Y/metadata/timestamp unchanged, I444 chroma output.
RED missing helper and missing native proc. GREEN pure constant,
bilinear, correlated edge, NV12 parity, bounds; full CTest 19/19 twice.
Native synthetic lossless H264 stock I420 vs companion I444: all six
format/metadata/luma/edge/flat/receipt checks passed on final build.
Actual YouTube VOD 854x480, 25 nonblack, 40 source/43 mixed audio
observations, CHROMA_PLAY selected=1 frames=30 advancing=1, exit0.
Ryzen7700 interpolation-only 2.257ms 480p / 5.265ms 720p /
10.851ms 1080p. CPU stage opt-in; no exact CfL, learned recovery,
hardware decode, HDR, sustained throughput, hosted SDK or
cross-platform qualification. No live profile changes or installation.

1080p follow-up: final companion passed native lossless H264
1920x1080 decoded-plane format, metadata, luma, edge, flat and receipt
checks (and repeated 128x96). Public 1080p VOD attempt failed with
no video/audio or decoded reconstruction count; cause unlocalized,
raw log removed by fixture cleanup. Do not report real online 1080p
qualification. Preserved final local companion and generated source
outside repo on Windows storage; no install/push.
