# Streaming Media Source for OBS

**Play internet video and audio directly in OBS, without a browser source.**

One native plugin, two source types, a shared playback dock. Queue links from different services, import collections, and route audio through the OBS mixer.

<p align="center">
  <img src="docs/streaming-media-dock.png" alt="Streaming Media playing YouTube with TikTok, Twitch and Kick queued" width="410">
  <img src="docs/streaming-audio-dock.png" alt="Streaming Audio playing Bandcamp with SoundCloud and YouTube queued" width="410">
</p>

<p align="center"><sub>Streaming Media and Streaming Audio in OBS 32.2, using the built-in Yami dark theme and real mixed-provider queues.</sub></p>

[**Explore the user guide and fresh native screenshots →**](https://myrqyry.github.io/streaming-media-source/)

[Quick start](#quick-start) · [Providers](#providers) · [Playlists](#playlists) · [Installation](#installation) · [Compatibility](#compatibility) · [Documentation](#documentation)

> **Development preview · 0.6.0** — source builds and downloadable CI test packages are available; no tagged binary release yet. [Build checks](https://github.com/myrqyry/streaming-media-source/actions) · [Changelog](CHANGELOG.md)

## Providers

| Service | Streaming Media (video + audio) | Streaming Audio (audio only) | Collection import |
| --- | --- | --- | --- |
| YouTube | Public videos | Dedicated audio streams | Public playlists, both sources |
| Twitch | Live channels, clips, completed VODs | — | — |
| Kick | Live channels, clips, completed VODs | — | — |
| TikTok | Public video posts, initial support | — | — |
| SoundCloud | — | Public MP3 and supported AAC HLS tracks | Public sets, audio only |
| Bandcamp | — | Public MP3 tracks | Public albums, audio only |

All listed individual-media paths have played real video and/or audio in isolated Linux OBS 32.2 tests. SoundCloud set import can skip unsupported URLs or encounter unplayable tracks; full collection playback remains unqualified. TikTok buffers a complete clip (known size, up to 64 MiB) before playback; other providers stream on demand. Spotify is not supported.

See [provider details](docs/providers.md) for accepted URL forms, seeking behavior and verification limits.

## Quick start

1. [Install the plugin and media engine](#installation), then start OBS.
2. Add **Sources → + → Streaming Media** for video or **Streaming Audio** for music.
3. Open **Docks → Streaming Media** and select the source by name.
4. Paste a public media link and choose **Play** or **Queue**.
5. Enable **Auto advance** to play the next queued item after a natural ending. Optionally enable **Pre-resolve next queued item (experimental)** in source properties to reduce transition latency for eligible finite direct-route media. Optionally enable **Skip private or removed items (with Auto advance)** in source properties to skip a bounded chain of explicitly unavailable items; the option defaults to off.

The dock includes native media controls, timeline, resolution, metadata, generated video previews, track artwork, drag-to-reorder queue rows and OBS theme integration. Audio-only sources select dedicated audio renditions and produce no video frames. Each source has its own queue and normal OBS mixer routing. **Resume playback on OBS startup** (enabled by default) restores the saved VOD position and play/pause state when OBS reopens; an explicitly stopped source stays stopped. Live sources reconnect rather than seeking. See the [restart behavior and seek limitations](docs/playback.md#resume-after-reopening-obs).

## Playlists

Mix supported services **in the same source's queue**. A video queue can contain YouTube, Twitch, Kick and TikTok; an audio queue can contain YouTube, SoundCloud and Bandcamp.

- **Queue** appends links or collection entries without interrupting playback.
- **Play** starts an individual item, or starts the first accepted collection entry and prepends the rest ahead of the existing queue.
- Import public YouTube playlists, SoundCloud sets and Bandcamp albums using the same URL field. Collection support depends on the selected source.
- Upcoming entries persist in the scene collection; artwork and metadata are cached for the session. Stop preserves the queue.
- Automatic advancement follows natural endings. Live channels need manual advancement. Failed resolution surfaces Retry unless the optional bounded private/removed-item skipping policy applies.

Up to 100 upcoming entries and 100,000 serialized queue JSON characters per source. Imports can be cancelled and preserve existing entries when either capacity limit is reached. Shuffle reorders upcoming entries once; Repeat One replays the current completed item, and Repeat Queue rotates completed items with Auto advance enabled. See the [playback and queue guide](docs/playback.md).

## Installation

Download a matching test package from the [verified Actions run](https://github.com/myrqyry/streaming-media-source/actions/runs/48935652892), or build a local package with the matching OBS SDK. Module-only packages require the separate media runtime described below:

```sh
# Linux OBS 32 example; install development dependencies first.
python3 scripts/prepare-runtime.py --output build/bundle/data/runtime --cache build/runtime-downloads
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release \
  -DSTREAMING_MEDIA_RUNTIME_DIR="$PWD/build/bundle/data/runtime"
cmake --build build -j2
ctest --test-dir build --output-on-failure
# Close OBS before installing.
cmake --install build --prefix "${XDG_CONFIG_HOME:-$HOME/.config}/obs-studio/plugins/obs-streaming-media"
```

The bundled Linux x86_64 runtime includes yt-dlp and Deno. Module-only builds can use a complete manually installed runtime or discover existing system tools. The dock provides runtime setup and opt-in managed extractor updates for complete bundled or manual runtime pairs on Linux x86_64, Windows x64 and macOS Intel/Apple Silicon. Linux update and rollback are qualified; Windows/macOS execution still needs native qualification. System executables are never replaced.

- [Build, install paths and local packaging](docs/build-install.md)
- [Manual media engine setup and verified upstream downloads](docs/runtime-setup.md)

## Compatibility

| Platform | OBS 32.2.0 SDK | OBS 33.0.3 SDK |
| --- | --- | --- |
| Linux x86_64 | Passed | Passed |
| Windows x64 | Passed | Passed |
| macOS Apple Silicon | Passed | Passed |
| macOS Intel | Passed | Passed |

**Build, test and packaging baseline:** All eight platform/SDK jobs passed at source checkpoint `0431678` in the [verified Actions run](https://github.com/myrqyry/streaming-media-source/actions/runs/48935652892) (OBS 32.2.0 and 33.0.3; Linux x86_64, Windows x64, macOS Intel and Apple Silicon). The run passed 17 CTests per Linux job and 16 per Windows/macOS job and produced eight module-only test archives (see [artifact review](third-party/hosted-artifact-review.json)). Choose the package matching your installed OBS and architecture; CI artifacts are not tagged releases and may expire. The hosted baseline at `0431678` does not cover optional seek activity, local decoder-side chroma reconstruction, private resume-bookmark persistence or the serialized queue-capacity fix. Native Linux playback tests cover the listed providers; module-only package qualification applies to the cited revision.

**Local regression checkpoint:** Linux with Core enabled: 22/22 CTests and 11/11 isolated native Properties checks. See [test scope](docs/ci.md#local-regression-checkpoint--2026-12-20).

**Runtime qualification:** native Linux OBS 32.2 is the exercised playback environment. OBS 33, Windows/macOS playback and Flatpak still need qualification. Build for the correct SDK and use its corresponding install layout. Do not install an OBS 33 module into OBS 32.

See [CI and package verification](docs/ci.md) and [release readiness](RELEASE_CHECKLIST.md).

## Integrations

Trusted OBS WebSocket clients can discover sources, submit queue requests, read playback health and check request receipts using the existing authenticated OBS server. A separate default-off source permission enables trusted playback and queue moderation controls in addition to request intake. No additional server or listening port is created.

[WebSocket API and example](docs/websocket.md)

## Additional components

### Selected rendition diagnostics

The dock reports the selected extractor rendition codec, dimensions and frame rate when known, alongside the actual decoded dimensions. HEVC and AV1 are recognized, including fallback to H.264 when higher renditions cannot be reached. These fields describe resolver metadata, not measured frame rate or confirmed hardware decoding. No signed media URLs are included.

### Async Image (Streaming Media)

Add **Async Image (Streaming Media)** for local PNG/JPEG/GIF and other image
formats supported by libobs. File polling and decoding run on a joined worker;
a new image replaces the displayed texture only after successful upload.
Failed or missing replacements retain the last good image with bounded retry
backoff. Clearing the path or enabling unload while hidden releases the
texture. Animated GIFs advance on the visible video clock with bounded
catch-up after stalls.

A single source retains at most one pending request and one decoded candidate.
The input file and retained decoded dimensions/memory are limited. GIF canvas,
frame count and cache memory are preflighted before native decoding; other
native decoder temporary allocations and texture-upload time are not hard bounded.
This is a separate source type, not a replacement for existing OBS sources.
Thumbnail downloads also decode on a bounded worker instead of the dock's
GUI thread.

Linux verification: `ctest --test-dir build --output-on-failure` includes
a real libobs graphics/pixel test when `xvfb-run` is available.

### Experimental decoder chroma reconstruction

An optional, separately built local Linux decoder companion reconstructs
supported 8-bit SDR 4:2:0 chroma before RGB conversion. The stock decoder
remains the default. See [local preparation and qualification](docs/chroma-decoder.md).

### Frontend-independent playback module

For an application embedding libobs rather than the OBS Studio frontend, configure the existing CMake project with `-DSTREAMING_MEDIA_BUILD_CORE=ON` and build the `obs-streaming-media-core` target. The optional module uses the exact same video/audio source registrations, resolver, queue, FFmpeg child, audio handoff and recovery logic. It does not link the OBS frontend API, register a Qt dock, register WebSocket handlers or register the async image source. It requires the matching libobs SDK/runtime and Qt Core, Gui and Network libraries. The default OBS Studio plugin target and installation are unchanged; the core target is deliberately not installed into OBS.

The embedding application must open this specific module, check its libobs module version and `streaming_media_core_abi()` (currently 2), and then initialize it. `streaming_media_core_url(const char*, bool audioOnly)` returns an allocated canonical public provider URL or null for an unsupported URL; free returned strings with libobs `bfree`. The core creates a QCoreApplication if the host has none and retains that self-created application for the process lifetime so remaining source workers can finish safely after module unload. Each source retains its own shared reference to the optional playlist server. It selects a bundled extractor/runtime under its supplied module data directory or the existing system runtime discovery. It does not load OBS's managed runtime configuration or provide updater UI. Keep sources destroyed before shutting down libobs. No provider support is widened by this adapter.

Core ABI 2 provides local-only queue control. The `streaming_media_queue_status_v1` source proc returns a JSON snapshot containing the current requested URL setting, upcoming items, autoAdvance, and a monotonic revision. Checked load commands canonicalize supported public URLs; direct OBS settings updates are reflected when their deferred source update is applied, including rejected or empty selections. `streaming_media_queue_v1` accepts an explicit operation and expected snapshot, returning a request ID and pending admission status. The existing video-thread queue processor checks the snapshot before applying edits, publishes a synchronized snapshot and receipt, and supports append, remove, move, clear, autoplay, load, play, next and shuffle. Repeat mode is a separate source setting (`repeat_mode`: 0 off, 1 one, 2 queue); the existing local command proc accepts `repeat` with the mode as target. The checked snapshot schema is unchanged. Poll the existing `streaming_media_request_status` proc for applied, stale or invalid. Applied means queue mutation/selection, not successful provider playback. Legacy Studio dock/remote interfaces remain unchanged.

## Troubleshooting

| Symptom | First check |
| --- | --- |
| Source missing | Correct OBS SDK and [install layout](docs/build-install.md#obs-version-and-install-layout); restart OBS. |
| Media engine missing | [Install or refresh the runtime](docs/runtime-setup.md). |
| Link no longer resolves | Check extractor updates and retry; rollback to the bundled extractor if needed. |
| TikTok does not open | Use a full public video URL; check file-size limit, available disk space and accessibility. |
| Collection has missing entries | Check availability and the queue's entry and serialized-size limits; some entries fail only at playback time. |
| Playback stalls | Hover the media status for decoder health, clock progress and retry information; try lower resolution or software decoding and retry resolution. |

Redact signed media URLs, credentials, local paths and private scene information before sharing logs.

## Documentation

| Guide | Contents |
| --- | --- |
| [Provider details](docs/providers.md) | URL formats, transport, limitations and tested media |
| [Playback and queue](docs/playback.md) | Imports, previews, recovery and theme integration |
| [Build and install](docs/build-install.md) | SDKs, runtime setup, install paths and local packages |
| [Media engine setup](docs/runtime-setup.md) | Official downloads and checksums |
| [WebSocket API](docs/websocket.md) | Authenticated queue requests |
| [Architecture and live verification](docs/architecture.md) | Native decoder, lock safety, smoke tests |
| [Experimental chroma decoder](docs/chroma-decoder.md) | Opt-in local Linux 4:2:0 to I444 companion, build and qualification |
| [CI](docs/ci.md) · [Release checklist](RELEASE_CHECKLIST.md) | Qualification and distribution gates |

## Scope and license

For public media you have permission to play or rebroadcast. No browser capture, cookie import, account login, private/member-only media or DRM circumvention. Ads and platform availability are not guaranteed. Use original public links; expiring media URLs are not persisted in scene settings.

Project code: [GPL-3.0-or-later](LICENSE). Third-party components retain their own licenses. See [licensing and distribution](docs/licensing.md) and [runtime notices](third-party/README.md).

Built on [OBS Studio](https://github.com/obsproject/obs-studio) and [yt-dlp](https://github.com/yt-dlp/yt-dlp), with [Deno](https://github.com/denoland/deno) for JavaScript execution.
