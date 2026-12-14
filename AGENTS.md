# Streaming Media
Standalone OBS C++/Qt Core plugin. Keep provider-specific validation, starting with YouTube and public Twitch/Kick
channels/clips/completed VODs and public TikTok video posts. The private OBS FFmpeg child is the default playback owner; preserve the opt-in local chroma companion boundary.
Do not widen supported hosts or generic extractor access without evidence. No unrelated Aftermarket edits.
Read ACTIVE_WORK.md before continuing. Build and run deterministic CTest,
then use the isolated libobs smoke for real network playback changes.
Never log signed URLs or raw extractor diagnostics in plugin messages or persist signed URLs in scene settings.
Keep parent/child filter locks disjoint: copy audio to AudioHandoff, sample dimensions on the video tick, and wait for the deferred child update before admitting output.
Keep agent/continuity files export-ignored; run source-export and README link checks for doc/CI changes.
Use the project-local provider-integration or streaming-media-lifecycle skill for the corresponding workflow. For CI/packaging use the existing shared obs-plugin-ci skill and the caller contracts in docs/ci.md.
Do not restart the user's OBS process or publish without explicit intent.

Streaming Audio shares the decoder/queue, but only accepts dedicated audio renditions for public YouTube videos and SoundCloud/Bandcamp tracks. Never silently substitute video, gated downloads or Spotify audio.
