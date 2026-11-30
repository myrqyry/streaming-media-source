---
name: streaming-media-lifecycle
description: Use for Streaming Media/Audio playback lifecycle signals, buffering and seek status, playback recovery, queue control and optional source actions. Not for widening providers, extracting private media or implementing another player.
---

# Streaming Media playback lifecycle

1. Read AGENTS.md, ACTIVE_WORK.md, docs/playback.md, docs/architecture.md and src/plugin.cpp. Existing OBS FFmpeg source owns playback; preserve provider-specific validation and audio-only constraints. Track decoder generation and seek serial rather than equating command intent with playback.
2. Reuse src/playback-health.hpp for clock observations and generation/seek freshness. Publish media_started only from verified playing/ready state with observed position, and media_ended only for the intended actual end. Distinguish VOD, live, buffering, retry, manual stop and fault. Do not claim a seek-complete signal unless the target generation is observed and a real contract is implemented.
3. Keep resolver, decoder, worker handoff and retry bounded. Invalidate stale asynchronous results after seek, source replacement, queue changes and shutdown. Never log or persist signed URLs or inject arbitrary extractor commands. No new mandatory plugin dependency.
4. Preserve existing mqr_source_actions_v1/mqr_source_action_v1 contract, with accepted action distinct from finished playback/seek. Health telemetry must not claim open or playing simply because a command was accepted.
5. Extend tests/recovery-test.cpp, tests/audio-handoff-test.cpp and tests/resume-bookmark-test.cpp for clock stall, retry bounds, seek/generation and restart. Run README.md/docs/build-install.md CTest, then isolated tests/obs-youtube-smoke.cpp through its documented real playback route when behavior depends on network/media. Report actual provider/network evidence separately; no restart of ordinary OBS.

Done: observed decoder/playback transitions and recovery are correct for the intended generation, with stale results and absent capabilities handled safely.

For provenance and designed behavioral cases see SOURCES.md and EVALS.md.
