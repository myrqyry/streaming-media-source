# Streaming Media
Native browser-free Streaming Media and Streaming Audio sources for OBS,
with bounded provider-specific routing for YouTube, Twitch, Kick, TikTok,
SoundCloud and Bandcamp according to source kind. Own resolution, rendition
validation, source lifecycle and per-source queues; delegate decoding to
the private OBS FFmpeg child by default. The optional local chroma
companion and frontend-independent Core preserve that ownership boundary.
Keep the module independent of Aftermarket, AudioBus and Veyax.

## Durable boundaries

- Preserve provider/source-kind validation and separate media/thumbnail
  host policy. Audio requires a dedicated rendition; no silent video
  fallback, arbitrary extractor route or authenticated/restricted media.
- All queue producers respect both 100 entries and 100,000 serialized
  JSON characters; rejected admission preserves existing entries.
- Resume bookmarks use serialized private OBS source settings, not
  editable public properties. Preserve legacy migration and generation
  cancellation when restoring saved transport.
- Streaming Audio settings and bookmark restoration apply on the source
  tick, preserving absent defaults. Core's self-created Qt application has
  process lifetime; sources retain shared playlist-server references through
  teardown, and hosts still destroy sources before `obs_shutdown()`.
- Remote submission and trusted moderation have independent explicit
  opt-ins. A command receipt is not a playback success receipt.
- Use the pinned shared CI engine and matching SDK/layout; distinguish
  local fixture tests, live-provider playback and hosted qualification.
  See [architecture](../docs/architecture.md), [playback](../docs/playback.md)
  and [CI](../docs/ci.md).
