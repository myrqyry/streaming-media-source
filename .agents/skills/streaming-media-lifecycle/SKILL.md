---
name: streaming-media-lifecycle
description: Use for Streaming Media/Audio decoder lifecycle, buffering and seek receipts, VOD recovery, indexed-seek reuse, lookahead, queue intent and optional source actions. Not for provider routing/host widening (provider-integration), CI/packaging (obs-plugin-ci), or another decoder implementation.
---

# Streaming Media playback lifecycle

1. Read AGENTS.md, ACTIVE_WORK.md, docs/playback.md, docs/architecture.md and src/plugin.cpp. The private FFmpeg child owns default playback; the opt-in local chroma decoder uses the same lifecycle boundary. Preserve source-kind and provider constraints.
2. Preserve lock ownership: child audio callbacks copy owned PCM into AudioHandoff, never call parent OBS source methods while the child lock is held. Forward outside decoder and queue locks on the consumer thread. Sample dimensions on video_tick into atomics, never acquire child filter locks in parent width/height callbacks. Do not admit output after a child settings update until the deferred update gate observes decoderUpdated; stale audio/frame/end signals belong to the old epoch.
3. Follow epoch, seek serial and observed playback state. Reuse playback-health.hpp and media-recovery.hpp. Distinguish admitted intent, actual playback, natural VOD end, manual stop, fault and bounded recovery. Preserve snapshot revision/full semantics; crossing generation/seek receipts are invalid, and the seek-activity hint is not seek completion. See the exact signatures and limitations in docs/architecture.md.
4. Keep async work bounded and identity-scoped. Read indexed-seek.hpp and lookahead.hpp when changing caches/speculation. Revalidate item, route, age, relevant settings/runtime identity and generation at handoff. Cancel or invalidate on the owning transport/queue/settings change as specified by each contract; keep speculative errors separate from foreground state. Preserve finite-HLS PTS rebasing, segment-boundary seeking and safe proxy rejection rather than inventing native seeking.
5. Enforce both persisted queue limits at every admission path; validate imports before selection and preserve admitted entries. Keep bookmarks in serialized private source settings, migrate legacy public values, and verify actual untouched/edited Properties closure with scripts/verify-properties-save.sh when changing save/load.
6. Keep action discovery, local command, moderation and Core queue receipts distinct from completed playback. Route mutations through the existing video-tick owner; retain permission checks and bounded requests. Never persist signed media URLs or log raw extractor diagnostics; use classified errors. No mandatory new dependency.
7. Extend the applicable recovery, audio-handoff, resume-bookmark, indexed-seek, lookahead or core-queue test. Build and run the configured CTest suite, then exercise the actual isolated libobs smoke for affected network/decoder behavior using documented flags in docs/architecture.md and tests/obs-youtube-smoke.cpp. Report deterministic, fault-injection and live-provider results separately. Never restart ordinary OBS.

Done: correct active-generation playback and receipt transitions, bounded ownership and recovery, stale-result rejection, optional capability fallback, and matching runtime evidence for any changed user path.

See SOURCES.md and EVALS.md for lineage and designed cases.
