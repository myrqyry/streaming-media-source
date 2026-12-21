# Architecture and live verification

[Back to overview](../README.md)

## Playback lock safety

The private decoder's audio capture callback does not call the parent
source. It copies PCM and its original timestamp into a preallocated,
bounded handoff queue. An independent consumer delivers the audio outside
the decoder and queue locks. Source changes invalidate pending PCM. Video
dimensions are sampled on the video tick and exposed atomically; the dock
reads the snapshot rather than acquiring nested source filter locks.
Decoder updates must be applied before accepting new playback output.
This removes the lock inversion identified in a production freeze stack.
VOD progress serializes seek, reset, observation and position reads with
a dedicated mutex; seek confirmation uses overflow-safe timestamp
differences. This protects progress state, not the entire decoder lifecycle.

Native OBS Stop, Restart and Play/Pause actions enter libobs's media-action
FIFO and are dispatched by the source video tick before the plugin tick.
Scene activation is dispatched on that same tick path. The plugin does
not add a second transport mailbox or coalesce those actions. Queue URL
comparison uses the same surrounding-whitespace normalization as source
settings updates. Native Core regressions cover reloading equivalent
URLs after Stop and worker-thread Stop/Restart ordering with a synthetic
extractor; they are not a sanitizer or active-decoder race qualification.

Streaming Audio does not carry `OBS_SOURCE_VIDEO`, so libobs invokes its
settings callback synchronously rather than deferring it to the video thread.
The plugin therefore coalesces audio settings and private-bookmark load
requests onto the existing source tick. Patch updates merge the stored
settings and preserve current values for absent defaults; a queue-only patch
must not reset playback speed/buffer or trigger another resolve. The native
audio update regression drives concurrent public OBS updates and checks this
no-reresolve contract with a synthetic extractor.

A Core-created `QCoreApplication` has process lifetime because libobs may
unload a module before all remaining sources are destroyed. Each source also
holds a shared reference to the optional playlist server, so module unload
cannot destroy it while a resolver is using it. Hosts must still destroy all
sources before `obs_shutdown()`; the lifetime regression unloads the module
with a live source, then releases that source normally before shutdown.

## Architecture

The bundled or system yt-dlp runs on a cancellable worker with explicit time/size bounds and without
loading user config. The resolver uses Qt HTTPS with bounded response sizes, deadlines and provider-specific CDN/redirect validation (no external curl process). It validates reachable video and audio
renditions before choosing them, preserves signed URLs verbatim, and for
supported VOD HLS playlists saves only the validated playlist metadata in a
private temporary directory. FFmpeg reads the segments on demand. TikTok uses a validated complete temporary MP4 from the bundled downloader instead; see [provider details](providers.md). A private
OBS Media Source renders video and forwards audio into the parent source;
the child's own output mixer is disabled to avoid double routing.

### Opt-in unavailable-item skipping

The extractor classifier emits a separate item-specific failure kind
only for recognized private/removed-item error lines, not generic
unavailability or non-retryable errors as a class. An exited extractor
may arm a generation-tagged, one-shot skip ticket. The next source tick
checks live settings, current URL, generation, queue commands, pause
intent and the next item before consuming it. A generation-tagged
continuation carries the consecutive skip budget across the deferred
settings update; cancellation invalidates it. A manual selection or
confirmed playback resets the three-skip budget. No provider scope or
normal recovery limits are changed. Native Linux Core tests use local
synthetic extractor processes; live error classification and every
possible concurrent transport/settings interleaving remain unqualified.

### Provider routing registry

The immutable C++17 `ProviderSpec` table in `src/resolver.cpp` owns
provider identity, canonicalization, extractor name/key mapping,
audio-only classification, media and thumbnail host policies, and queue
labels for the six supported providers. Public validation wrappers retain
their existing URL checks and separate media/thumbnail policies. YouTube
video-ID validation and original queue spelling remain in the queue layer.
Provider-specific format selection and HLS handling remain explicit;
the registry is not a dynamic plugin loader or a generic extractor route.

The registry contract test freezes 19 representative route outputs and
1,568 media/thumbnail decisions from the pre-refactor implementation.
All match on Linux; this is regression coverage, not an exhaustive proof
of equivalence for arbitrary URLs or new native provider qualification.

### Next-item lookahead

The existing resolver worker owns foreground and single-slot speculative
jobs. A foreground request takes precedence. The video tick checks
eligibility at most every 250 ms near the end of confirmed finite playback.
A separate atomic speculative token allows cancellation without advancing
the playing decoder's epoch. The worker uses the existing extractor and
provider-probe pipeline with a shared 12-second deadline. It retains at
most one successful finite result and does not publish speculative errors
to playback or auto-skip state. It does not download TikTok media or
prepare a loopback playlist. Queue commands and source settings updates
discard speculative state; seek, pause and ordinary cancellation also
invalidate it. No signed URLs are persisted or added to logs.

The ready result is keyed by exact requested URL, generation, resolution,
hardware decode, speed, buffer, source kind, proxy-environment digest and
selected runtime paths. The natural-end continuation can consume a matching
result no older than 60 seconds; route/runtime identity is checked again
at decoder handoff. An unready or invalid slot falls back to the ordinary
foreground request. Early prefetched decoder error or a 15-second startup
deadline can trigger a fresh resolve once, subject to transport intent.
No new worker pool, pre-opened decoder or gapless audio promise. Runtime
identity does not detect arbitrary network changes or in-place replacement
of a binary at the same path. Native fault-injection for the fallback and
exhaustive command interleavings remain outstanding.

### Indexed seek reuse

The active source retains at most one immutable validated full indexed
manifest in memory, scoped to the requested item, quality, source kind,
and a digest of proxy environment settings. Manual indexed seeks pass
the snapshot to the resolver worker before clearing the old decoder
generation. Ordinary loads, stop, reload and recovery invalidate it.
Reuse requires a matching direct playback route and age under 60 seconds,
and the existing provider-bounded HTTPS probe checks the destination
initialization map and media segment. A cache hit retains the original
validation timestamp. Route and age are checked again before decoder
handoff. Cache misses use the existing fresh resolution path; a failed
cached opening can fall back once without consuming ordinary recovery
attempts, unless pending manual actions take precedence.
No signed URLs are added to logs or scene settings. The existing
generation gate discards stale worker results. Route identity describes
the proxy environment, not arbitrary system network changes.

### Owned temporary media

On POSIX, new manifest and temporary MP4 directories live under a
versioned per-user private root in the system temporary directory.
Each directory has a version marker and an exclusive advisory lease
held until the decoder/source releases the directory. Startup cleanup
examines at most 64 candidate directories and 256 recognized media files
per candidate. It removes only same-user, marked directories with an
acquired lease and no unexpected, linked, nested or recently modified
entries. A one-hour age threshold is deliberately conservative.
Legacy temporary paths and unrecognized contents are never swept.
If the private root or lease cannot be established, ordinary temporary
directory cleanup remains available without crash reclamation.

The Linux test covers abrupt process exit, aged manifests and MP4s,
a second process holding an aged lease, ordinary teardown, fresh
orphans, unknown files and symlink preservation. This does not establish
cleanup of escaped extractor descendants or arbitrary crashed-process
files. Windows retains normal temporary-directory destruction only;
macOS runtime behavior remains unqualified.

## Isolated playback smoke

Run from the repository root on Linux with a matching OBS installation. This exercises real network playback independently of the [deterministic CI matrix](ci.md).

```sh
xvfb-run -a timeout 200 build/obs-youtube-smoke \
  "$PWD/build/obs-streaming-media.so" \
  'https://www.youtube.com/watch?v=aqz-KE-bpKQ'
```

To exercise the real loaded module and dock source-creation actions
without a network request, use a disposable libobs scene:

```sh
SMOKE_DOCK_CREATE=1 xvfb-run -a timeout 45 build/obs-youtube-smoke \
  "$PWD/build/obs-streaming-media.so" ''
```

This checks both real source types, empty URLs, registered status
procedures and immediate UUID selection. The scene provider is injected
because this harness has no OBS frontend window; it does not qualify
Studio Mode routing in a real OBS GUI.

For restart-position testing, use the same executable and a private
temporary directory. Set `SMOKE_RESTART_FILE` to a path in that directory,
and run separate processes with `SMOKE_RESTART_MODE=record`, `restore`,
then `stopped`. The harness uses real `obs_save_source` and
`obs_load_source` serialization and checks paused stability, actual
resumed pixels/audio, queue preservation and stopped-state persistence.
For automatic playing-state restoration, use `record-playing` and
`restore-playing` with a fresh bookmark file; set `SMOKE_AUDIO=1` on both
runs to test the audio source. The test URL must be a supported finite item.
See [startup resume](playback.md#resume-after-reopening-obs).

To check that private resume-bookmark saves do not trigger false
unsaved-changes warnings in OBS Properties and that legacy public bookmarks
migrate correctly, run the isolated Linux probe with a matching OBS SDK
and built module:

```sh
bash scripts/verify-properties-save.sh "$PWD/build/obs-streaming-media.so"
```

The probe uses an isolated OBS profile, Xvfb and an intentionally failing
offline extractor fixture. It exercises Properties and persistence, not
successful provider playback or decoder seeking.

For a staged bundled build, set `SMOKE_MODULE_DATA` to the staged
`data/` directory and point the test at the staged module binary.
The test can run with an empty PATH and a fresh HOME to verify runtime
independence.

This network-dependent isolated libobs test checks actual rendered pixels,
nonzero source and mixed audio, pause, seek and resume; actual Qt widget thumbnail, queue editing, next playback, natural EOF auto advance, stop preservation and teardown. It is intentionally
separate from the deterministic CTest suite. To exercise recovery, run
the same command with `SMOKE_RECOVERY=1` in the environment: this stops
the actual private FFmpeg decoder mid-video, checks fresh resolution,
position and mixer audio recovery, and cancels a second scheduled retry
using the parent Stop action. This is an injected decoder interruption,
not a simulated network outage. Set `SMOKE_PLAYLIST_IMPORT=1` to exercise
real public playlist enumeration, cancellation, append while playing,
capacity limits, metadata, Play and source teardown. Set
`SMOKE_PLAYLIST_DRAG=1` for the
real X11 drag-reorder test in the normal playback smoke (requires Python
Xlib). It validates that public titles and thumbnails load and that the
actual persisted queue order changes. For Twitch, set `SMOKE_TWITCH_LIVE=1` and pass a live channel URL, or
`SMOKE_TWITCH_CLIP=1` and pass a public clip URL. These modes check real
video/audio, current title/author and thumbnail, metadata and thumbnail
of a different queued Twitch item, continued mixer audio, stop and source
teardown; the clip mode additionally exercises transport. Set
`SMOKE_TWITCH_VOD=1` and supply a public completed VOD URL to test
transport, queue metadata and an actual near-end seek and natural
auto advance to a second public VOD. The two sampled recording IDs in
the harness may expire; set `SMOKE_TWITCH_VOD_NEXT` to a different accessible
public recording to replace the default next item. Test logs from FFmpeg may contain
temporary signed media URLs; redact before sharing.

Use `SMOKE_AUDIO=1` for the audio source, and `SMOKE_GENERATED_PREVIEW=1` to exercise captured thumbnails. See [provider details](providers.md) for additional Kick modes.

## Local source actions, version 1

Optional native integrations can query the source proc
`mqr_source_actions_v1(out string json)` for a JSON array of descriptors,
each containing a stable ASCII `id` and a human-readable `label`.
They can invoke a listed action through
`mqr_source_action_v1(string id, out bool accepted)`. Version 1 has no
arbitrary arguments, shell execution, or network endpoint. The producer
owns validation, queue admission and execution. Accepted means queued, not
completed; unknown actions, full queues and shutdown are refused.
The existing video-tick queue remains the only mutation owner. The
current actions are next, auto-advance-on and auto-advance-off.

Resolution and managed runtime validation use the same worker-thread
process runner with a monotonic deadline, cancellation, bounded retained
stdout and stderr tail. On POSIX, each owned extractor process starts
in its own process group; cancellation and timeout kill that group while
its leader is still owned by QProcess. The same mechanism is used by
playlist imports, provider metadata requests and temporary TikTok downloads.
The Linux regression exercises actual spawned descendants on cancellation,
timeout and direct QProcess termination. This does not contain processes
that deliberately leave the group, guarantee cleanup after the leader has
already exited or after an OBS crash, or bound Qt's internal pipe buffering.
Windows retains direct-child termination pending Job Object qualification;
macOS process-group behavior has not been tested on that host.

## Trusted WebSocket moderation

The existing vendor adapter maps a fixed set of transport and queue
moderation operations to the additive source procedure
`streaming_media_moderate_v1`. Admission and source-tick processing
both require request intake and separate moderator permission. Commands
share the existing bounded queue and receipt store. Queue edits compare
the caller's complete ordered observed list against the current
serialized queue before applying; stale indices cannot silently edit a
different entry. Existing local procedures and submission semantics
are unchanged. GetPlaybackHealth projects only health fields from the
unified receipt. Existing OBS authentication is the trust boundary; the
source flags do not restrict generic OBS WebSocket requests. Receipt
completion is dispatch/application evidence, not provider playback
qualification. The native Core module exposes the source proc but does
not register any WebSocket vendor or network service.

## Revision-aware dock snapshot, version 1

Both modules expose the additive `streaming_media_snapshot_v1` source
procedure. Input `seenRev` is zero for a forced full receipt or the last
accepted positive revision. Outputs `rev` and `full` identify a receipt.
A full receipt carries the applied URL, raw queue settings, Auto advance,
repeat mode, title, error, normalized metadata JSON and dimensions.
Every valid receipt includes playback phase, sample/progress age, recovery
attempts, observed buffering and audio queue/overflow health. Static
fields are omitted when the revision matches. The fields are typed
calldata rather than another JSON envelope.

The source compares implicitly shared static strings and scalar values
under its existing mutex on read; no manual writer revision bumps or
tick-owned JSON serialization are necessary. Revisions are monotonic
across source instances in the module. Health is sampled once for playback
and buffering, then checked against the decoder generation and seek
serial; a crossing transport transition returns revision zero. This
is not an atomic transaction with the separate OBS playback clock,
decoder state or audio callback. Applied settings can lag a pending OBS
settings update until its callback runs.

The dock resets its receipt on source change or absence, forces a full
refresh every 16 polls (nominally four seconds), and falls back to legacy
procedures/settings on missing or invalid receipts. Five regular
status/info/health calls become one; preview capture and native clock
queries retain their existing paths. Queue parsing was already gated on
the queue string, and remains gated. Unchanged receipts avoid metadata
JSON parsing. No CPU-time or lock-contention improvement is claimed
without profiling.

Linux native Core source tests cover initial/full and unchanged receipts,
applied settings revisions and error publication. A dock fixture covers
full/delta, health labels, changed metadata, absent/invalid receipt
fallback and restoration. Real Twitch indexed VOD playback, dock pause/
resume, external pause/resume, seek, video/audio and teardown passed.
Cross-platform and exhaustive concurrent transport qualification remain
outstanding.

## Local playback health, version 1

Optional native consumers can call the source procedure
`streaming_media_playback_health_v1(out string phase, out int sampleAgeMs, out int progressAgeMs, out int recoveryAttempts)`
on a held Streaming Media or Streaming Audio source reference. The snapshot
is a small coherent copy of video-tick observations, not a network request.
It contains no source URLs, credentials or media payloads.

Phases: `unknown`, `idle`, `opening`, `starting`, `playing`, `paused`,
`buffering`, `live_unverified`, `clock_stalled`, `startup_stalled`,
`recovering`, `ended`,
`error`. A playing VOD requires observed positive decoder clock advancement;
five seconds of a stationary previously advancing clock is `clock_stalled`.
Seeks, clock reversals, phase changes, media epochs and sampling gaps clear
progress evidence. A continuous VOD decoder PLAYING observation without any
confirmed advancement for ten seconds is `startup_stalled` (including zero
or positive stationary clock values). Opening, buffering, pause, seek and
live startup do not count toward that window. Samples older than two seconds or from a superseded
epoch/seek are unknown. Ages are milliseconds and -1 means unavailable.
Recovery attempts count the existing bounded two-attempt recovery plan;
unknown snapshots do not establish a retry count. A startup stall has no measured last-advance age (-1) and is distinct
from a previously advancing clock stall. Live decoder state alone does not
establish delivery or freshness and is intentionally marked unverified.

The existing media status tooltip consumes this optional procedure.
There is no new automatic recovery or scene-switching action based on these
observations. No bitrate, RTT, packet-loss or frozen-frame claim is inferred
from the decoder clock. Future consumers must treat unknown data separately
from failure and use user-authorized policy with explicit recovery windows.

The health classifier and expiry are covered by recovery-test. The isolated
native playback smoke can be run with `SMOKE_PLAYBACK_HEALTH=1` using the
normal YouTube smoke command. It exercises actual decoded video and mixed
audio, dock tooltip, pause beyond the stall threshold, resume and stop.

### Decoder buffering observations

Both native module variants publish `streaming_media_buffering_health_v1` (`episodes`, `observedMs`, `currentMs`, `sampleAgeMs`). Counts and durations describe the current decoder generation and seek serial, including reset on re-resolution/recovery. A duration counts only the interval between consecutive BUFFERING observations no more than two seconds apart. Gaps split episodes without inventing time; pause/opening/playing close them. Stale or missing observations return -1, and `currentMs` is -1 outside buffering. These are sampled decoder reports, not measured network starvation, downloaded bytes, latency, or frame delivery. The older health proc remains unchanged.

The dock displays current observed buffering time, cumulative episode count and duration in the status tooltip, and startup/clock stalls and recovery in the visible status. No automatic policy or network buffer size is changed. `SMOKE_BUFFER_FAULT=1` with `LD_PRELOAD=build/libsm-clock-fault.so` (inside the xvfb-run environment) injects only the private decoder's reported BUFFERING state during actual native playback and tests the new proc, visible status, tooltip, cleared state, pause/resume/stop. This is a synthetic observation fault, not a real network outage.

### Clock-stall recovery qualification

The default-off experimental source setting `recover_clock_stalls` requires
`auto_recover` and uses the existing bounded recovery plan. In the Linux
native smoke harness, `SMOKE_CLOCK_FAULT=1` with
`LD_PRELOAD=build/libsm-clock-fault.so` freezes only the private child's
reported clock after actual video and mixed audio are playing. The test
verifies diagnosis without retry by default, one retry after enabling,
fresh resolution and position/audio restoration, and pause/stop behavior.
The injection library is test-only, not part of the production plugin.
This is a clock-observation fault, not a decoder freeze or network outage.

### Selected rendition live receipt

Run the isolated native playback harness with `SMOKE_RENDITION_ONLY=1`
for a provider-independent decoded-video/audio and rendition receipt rather
than the provider-specific thumbnail and queue checks. Optionally set
`SMOKE_MAX_HEIGHT=1440` (144–2160) and `SMOKE_EXPECT_CODEC=HEVC` to require a
specific selected codec. This mode requires reported video codec and height,
checks selected dimensions against the decoded source dimensions and the
requested cap, and prints only bounded rendition metadata. Use an isolated
HOME and module configuration and the already prepared runtime data.
The receipt describes the extractor-selected codec and FPS, not hardware
acceleration or measured frame cadence.

### Seek activity for optional presentation filters

The video source exposes the read-only
`streaming_media_seek_activity_v1(out bool active)` proc. It reports an
admitted direct seek for 750 ms, extended by another admitted seek, or
a pending/indexed segment seek while its reopening gate is active.
A stop or source epoch change invalidates the preceding request.
This is an advisory presentation hint, not evidence that a decoder
has completed seeking, and is not a transport control. The audio-only
source always reports false. Consumers should poll outside rendering,
bind to the exact parent source and expire cached hints.
`SMOKE_SEEK_ACTIVITY_ONLY=1` exercises the live VOD receipt, admitted
seek, decoder clock settling and stop in the isolated native harness.

For actual cross-plugin qualification, additionally set
`SMOKE_SEEK_HYPERSHADER_MODULE` and `SMOKE_SEEK_HYPERSHADER_DATA` to the
absolute rebuilt module and matching data paths. The harness attaches
Adaptive Restoration to the actual video source, observes the
filter's cached receipt become available, active, then inactive,
and removes the filter before teardown.

## Source procedures & Core ABI reference

The following 18 literal registrations in `src/plugin.cpp` are shared by the video and audio sources except for the two Core-only queue procedures. Input fields are unmarked; output fields use `out`. Probe optional procedures on the held source reference; a successful receipt or admission is not decoder completion. The full snapshot signature is intentionally shown, including every typed field.

| Procedure signature | Purpose |
| --- | --- |
| `void mqr_source_actions_v1(out string json)` | Discover optional local source actions. |
| `void mqr_source_action_v1(string id, out bool accepted)` | Request a local action; accepted is not playback completion. |
| `void streaming_media_command(string op, string url, int row, int target)` | Local queue and transport command. |
| `void streaming_media_queue_v1(string op, string url, int row, int target, string expected, out string requestId, out string status)` | Core-only snapshot-checked queue command; returns a receipt. |
| `void streaming_media_queue_status_v1(out string json)` | Core-only queue snapshot JSON. |
| `void streaming_media_snapshot_v1(int seenRev, out int rev, out bool full, out string url, out string queue, out string title, out string error, out string info, out bool autoAdvance, out int repeatMode, out int width, out int height, out string phase, out int sampleAgeMs, out int progressAgeMs, out int recoveryAttempts, out int episodes, out int observedMs, out int currentMs, out int queuedUs, out int overflowDrops)` | Revision-aware applied settings and live health; see snapshot semantics above. |
| `void streaming_media_status(out string title, out string error, out int width, out int height)` | Legacy title, error and dimensions. |
| `void streaming_media_audio_health_v1(out int queuedUs, out int overflowDrops)` | Queued audio time and lifetime overflow drops. |
| `void streaming_media_chroma_v1(out bool requested, out bool available, out bool selected, out int frames)` | Optional decoder status and reconstructed frame count. |
| `void streaming_media_seek_activity_v1(out bool active)` | Advisory admitted/pending seek hint; audio-only is false. |
| `void streaming_media_playback_health_v1(out string phase, out int sampleAgeMs, out int progressAgeMs, out int recoveryAttempts)` | Playback phase, sample/progress age and recovery attempts. |
| `void streaming_media_buffering_health_v1(out int episodes, out int observedMs, out int currentMs, out int sampleAgeMs)` | Sampled buffering episodes and time. |
| `void streaming_media_preview(int seen, out int generation, out int width, out int height, out string pixels)` | Generation-aware still preview; RGBX data. |
| `void streaming_media_info(out string json)` | Normalized metadata without raw rendition URLs. |
| `void streaming_media_moderate_v1(string op, string expected, int row, int target, out string requestId, out string status)` | Permission-gated trusted moderation with expected-state receipt. |
| `void streaming_media_submit(string url, out string requestId, out string status)` | Permission-gated remote URL admission. |
| `void streaming_media_request_status(string requestId, out string status)` | Poll an asynchronous request receipt. |
| `void streaming_media_import(string urls, bool play, out string requestId)` | Bounded collection import; receipt is not playback completion. |

Core-only C exports (the host must check the ABI before using the URL validator):

| Export | Contract |
| --- | --- |
| `int streaming_media_core_abi(void)` | Returns ABI version 2. |
| `char* streaming_media_core_url(const char* url, bool audioOnly)` | Canonical public provider URL or null for invalid input; release the returned allocation with libobs `bfree`. |

For the source definitions and handler implementations, use `src/plugin.cpp`. This reference is code-observed at `2db54e8`, not an additional ABI/runtime qualification.
