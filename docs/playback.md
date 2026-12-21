# Playback and queue guide

[Back to overview](../README.md)

## Playback dock

Open **Docks → Streaming Media**. Choose an existing Streaming Media or Streaming Audio source
by name; the picker follows its stable UUID, not the current scene item name.
If you do not have a source yet, choose **Add source → Streaming Media**
or **Streaming Audio** in the dock. This creates an empty source with
a unique name in the current scene (the preview scene in Studio Mode),
selects it immediately, and focuses the URL field. The picker also discovers
sources added through OBS. While streaming or recording, adding a source
requires confirmation; if the destination changes during confirmation,
the action is refused. Dock-created sources currently have no native
undo entry: remove the source through OBS Sources if needed. Creating a
source does not start playback.
Paste a media link and select Play or Queue. The current thumbnail, title,
actual decoded resolution, state, timeline and transport controls are shown
without a browser. The queue is stored per source in the scene collection.
Double-click an item to play it, or use the arrows and remove button.
Surrounding whitespace does not change the selected URL identity; loading
or advancing to the same URL after Stop restarts resolution.
Pause/Play immediately reflects the requested transport action and reconciles with the decoder state; rapid successive clicks do not send duplicate pause commands based on stale dock polling. The dock preview remains a still image, not a live video monitor.
Auto advance is off by default; when enabled it advances after an
observed natural VOD end. Stop leaves upcoming entries intact. A premature
decoder end or error normally preserves the queue and surfaces Retry, which
resolves a fresh URL. Enable or disable automatic recovery in source properties
(**Recover interrupted playback**, enabled by default).

The separate **Skip private or removed items (with Auto advance)** source
property defaults to off. With both options enabled, an explicitly private
or uploader-removed item can advance to the next queued item. Ambiguous
unavailability, HTTP errors, provider/runtime/network/access failures and
decoder interruptions are not skip eligible. At most three consecutive
automatic skips are allowed; actual playing media or a manual selection
resets the budget. A duplicate next item is not automatically reopened.
Stop, pause, changed selection and pending queue commands invalidate or
suppress the pending skip. The last failed item remains selected when
there is no eligible next item or the limit is reached.

Linux Core tests exercise real OBS settings, queue snapshots and source
ticks with isolated synthetic extractor diagnostics. These tests do not
establish the accuracy of every live provider's diagnostic wording.

### Optional next-item lookahead

Enable **Pre-resolve next queued item (experimental)** in source properties
alongside Auto advance. During the final 20 seconds of a confirmed playing
recording longer than 30 seconds, the source can resolve its first upcoming
item without interrupting current playback. Repeat One, live playback,
TikTok downloads and explicit playback-proxy sessions are excluded. This
option defaults to off, since speculative extraction can consume additional
network traffic. No second decoder is opened.

A matching, successfully resolved finite item can be reused at natural EOF.
The slot expires after 60 seconds, and queue commands, settings updates,
seeking, pause, stop and generation changes invalidate speculative work.
Unready, expired or mismatched results take the normal resolution path.
A failed prefetched decoder opening can retry with fresh resolution.
This is not guaranteed gapless playback: the decoder still has to open.

Linux native comparison using the same Twitch progressive clip and indexed
VOD measured 4.674 s without lookahead and 1.565 s with lookahead from
media-ended to media-started (one run each, changing video and mixed audio
verified). The ready-slot reuse log appeared before the next decoder opened,
with no second extraction of that destination. The proposed 1.5 s target
was not met in this sample. A subsequent Linux indexed Twitch VOD-to-clip
transition measured 766 ms with lookahead enabled after correcting the
Twitch clips extractor name. That is a different media pair, not another
measurement of the clip-to-VOD comparison. Other providers, platforms, cancellation races
and decoder-opening fallback have not received new live fault-injection
qualification.

### Generated playback previews

The dock captures its own still from the existing OBS media decoder when
video is available. A small aspect-preserving image (at most 320 × 180)
is rendered and read back over separate video ticks, once per playback
generation; it is not a continuous video preview. The captured image
takes priority over provider thumbnails and is reused for matching queue
entries in the bounded session cache. There is no extra media download,
browser, second decoder, or persistent screenshot file. A provider image
remains a fallback before video is available or if capture fails.
Unplayed queue items still use provider thumbnails when available.

### Visual playlists

Upcoming videos show a thumbnail, title and channel name, with full
metadata and original URL in the tooltip. Drag rows to reorder them,
or use the existing move buttons. Reordering is applied by the source;
a drag is discarded if the selected source or queue changed mid-gesture.

Public YouTube oEmbed metadata and fixed-host thumbnail requests are
asynchronous, bounded and cached in memory by video ID. Only visible
rows are requested, one at a time; unavailable metadata falls back to
the video ID without blocking playback. The delegate inherits the OBS
theme and selection palette. Queue entries remain original URLs in
scene settings.
YouTube thumbnail completion uses the same fixed request URL as the
visible-row fetch, independent of extractor thumbnail metadata. Changed
provider URLs discard stale decoded thumbnails; captured playback frames
retain priority.

### Import collections

Copy a public YouTube playlist link (for example,
`https://www.youtube.com/playlist?list=...`). Streaming Audio also accepts public SoundCloud sets and Bandcamp albums; see [provider details](providers.md) for limitations. Open **Docks → Streaming Media**,
select the source you want to control, and paste the link into the existing URL field.

Choose the action that matches what you want to happen:

- **Queue** appends available entries in collection order, preserving the
  current video and the existing auto-advance setting.
- **Play** selects the first accepted entry, prepends the rest ahead of
  existing upcoming videos, and enables Auto advance. Existing queued
  entries are never evicted.
- A video URL with a supported playlist ID offers **This video** or
  **Entire playlist**. Dynamic mixes and authenticated playlists are
  outside the supported scope.
- An independent asynchronous yt-dlp flat-playlist request enumerates
  metadata without resolving each item's actual media streams. It examines
  at most 101 entries per import, with a 45-second deadline and 4 MiB
  response limit. The queue enforces both its entry limit and serialized-size limit.
- Cancel while importing to leave playback and queue unchanged. A source
  change cancels an in-flight enumeration; the resulting batch is applied
  to its original source, never a different selected source.
- Known inaccessible entries are skipped; entries unavailable only at
  playback time may still fail later. The dock reports the number actually
  queued and capacity limits.
- Titles, channel names and known durations populate the in-memory metadata
  cache. Thumbnails still use the existing fixed-host fetcher. The queue
  duration summary covers upcoming videos, excludes the currently playing
  video, and identifies entries with unknown durations. URLs survive an OBS
  restart, but imported duration metadata is session-only. Reimporting a
  playlist adds entries; it is not a metadata-refresh operation.

The queue limit is shared across providers within each source: at most 100 entries and 100,000 serialized JSON characters. Append and import preserve existing items when either limit is reached. Video and audio sources maintain separate queues. Large playlists are
truncated rather than paginated; importing the same playlist again may add
duplicates. The capacity check prevents creating new oversized queues;
it does not repair older serialized queues that exceed the loader limit.

### Shuffle and repeat

**Shuffle** is an explicit one-shot reorder of the upcoming list, not a
persistent randomized playback policy. It preserves all entries (including
duplicates) and never reloads the current item. The repeat selector persists
per source: Off is the default, One reopens the completed VOD independently
of Auto advance, and Queue requires Auto advance and rotates the completed
item to the tail. Queue mode also repeats a single current item when no
upcoming entries remain. Rotation preserves the 100-entry limit; a rotation
that cannot fit the serialized queue budget leaves the queue unchanged.
Repeat operates only on observed natural finite-media endings, never an
extractor failure, premature decoder end or live disconnect. Manual Next
consumes the first upcoming item regardless of repeat mode. Stop does not
start another item. Unavailable-item skipping is separate and does not
reinsert failed items.

Linux isolated native Twitch test: shuffle via the dock, repeat selection
via the combo activation signal, natural end of the actual progressive clip,
same clip restarted with queue preserved, another natural end rotating the
clip to the tail and starting an indexed VOD with changing video and mixer
audio, then Stop and teardown. The audio source shares the same queue
implementation; native audio-only repeat playback and other platforms
remain unqualified.

**Verified in 0.6.0:** the bundled engine imported a public Blender uploads
playlist with an empty PATH and a fresh HOME. Queue added 99 entries alongside
one existing entry without interrupting playback. Play selected the first video,
preserved the existing queue, enabled automatic advancement, and restored actual
video and mixer audio. Cancellation and the normal playback regression also passed.

### Resume after reopening OBS

Both Streaming Media and Streaming Audio have **Resume playback on OBS
startup** in source Properties, enabled by default. During OBS's normal
scene-collection save, the source records its last observed playback position
(in milliseconds) and requested transport state. On the next load it
resolves fresh media URLs and restores the position through the existing
VOD recovery/seek path. Paused playback stays paused; explicitly stopped
or naturally ended media stays stopped unless auto advance selected a new
item. The remaining queue is preserved by the existing scene settings.
Live streams reconnect rather than seeking to an old live timestamp.

The initial activation after restoring a bookmark does not invoke
**Restart on scene activation**; later activations still honor that setting.
Manual Restart and selecting another item start from the beginning.
Disabling startup resume skips restoration of the saved position and
transport state and clears the bookmark on the next normal OBS save.

The bookmark is tied to the source UUID and selected URL using a digest;
renaming a source does not change it, but copying settings to another
source or changing the URL does not apply the old position. No resolved
stream URLs, credentials, or additional downloaded media are saved.
An older scene without a bookmark starts normally.
The bookmark is stored in OBS's serialized private source settings, not
the public source properties. Scene saves and transport progress do not
mark the Properties dialog as edited. Legacy bookmarks in public
settings are read on source creation and removed before the editor
takes its settings snapshot; subsequent saves use private settings.
The OBS load callback restores private bookmarks using the existing
generation-cancelled playback path after libobs installs private settings.
Streaming Audio applies that restoration on its next source tick, matching
its deferred settings ownership; video-source behavior is unchanged.
The native Properties regression probe exercises the untouched close, real
edit confirmation, legacy migration, private stopped/paused restoration
and save during transport changes using an offline extractor fixture.


Restoration is approximate: provider seek accuracy, FFmpeg keyframes,
and indexed HLS segment boundaries can move the actual position slightly.
The restored paused path waits for the decoder clock to settle before
exposing the output. Normal closing/saving is supported; there is no
independent ten-second crash checkpoint journal yet, so forced termination
can lose progress since OBS last saved the collection. Startup recovery
cannot restore an unavailable or expired provider item.

Verified in separate isolated Linux OBS 32.2/libobs processes using a
public YouTube video and a dedicated audio rendition. The video bookmark
was restored paused, subsequently resumed actual video and mixed audio,
and remained stopped after a further reload. The audio source resumed
automatically with actual mixed audio. Other providers, live reconnection,
long-distance seeks, and the full GUI shutdown/reopen workflow have not
been separately qualified for this feature.

### Playback recovery

After playback has started, an unexpected decoder stop, early end or error
schedules a fresh resolution. A selected video has at most two automatic
attempts, with one- and three-second backoff delays. A recovered VOD seeks
back to its last observed playback position before admitting picture and
audio; live streams, where supported, reconnect at the live position.
A failed recovery resolution uses the remaining retry budget. Initial
extraction errors do not automatically retry. Stop, manual restart and
selecting another video cancel pending recovery; the upcoming queue is
not consumed by an interruption. The Retry button still restarts from
the beginning and grants a new retry budget.

**Recover stalled VOD clock (experimental)** is a separate, default-off
source property requiring Recover interrupted playback. It uses the same
two-attempt budget after a confirmed five-second clock stall or ten-second
startup stall, preserving the last observed VOD position. Live sources,
intentional pauses, pending seeks and queued transport actions are excluded.
When disabled or out of retries, clock diagnoses remain informational;
the decoder is not stopped solely because of a stall. A clock stall does
not prove a network outage. Recovery may fail if the provider remains
unavailable.

### Theme integration

The dock uses OBS's native media and utility icon classes, theme-provided
typography, inherited widget palettes and style metrics. Its icons refresh
on OBS theme changes and Qt style/palette/font changes; playback polling
does not overwrite theme icons. Preview dimensions adapt to font size and
dock width, and the cached thumbnail is scaled at the device pixel ratio.
Ten-second seek buttons use explicit −10/+10 labels rather than ambiguous
playlist icons. The Qt fallback supports styles that lack OBS icon classes.

The deterministic dock-theme-test checks live stylesheet icon replacement
and responsive preview sizing without a live video. The actual dock has also
been visually inspected in a disposable OBS 32.2 profile with Colorway Fluffy
Dark. This does not qualify every third-party theme or display scale.
