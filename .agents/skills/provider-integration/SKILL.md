---
name: provider-integration
description: Use for adding or debugging Streaming Media/Audio provider URL routes, extractor identity, media or thumbnail host policy, format selection and collection imports. Not for playback recovery/seek ownership (streaming-media-lifecycle) or package changes (obs-plugin-ci).
---

# Provider integration

1. Read AGENTS.md, docs/providers.md, docs/runtime-setup.md, src/resolver.hpp and src/resolver.cpp. Establish the exact public URL and observed provider behavior. Do not introduce generic extractor access, cookies, authentication, DRM bypass or cross-provider CDN wildcards.
2. Route through the immutable ProviderSpec registry, its canonicalization/extractor/key/label and separate host policies. Preserve strict URL validation, including HTTPS, port, user info, characters and length. YouTube video-ID rules remain in the queue layer; do not assume all providers use the same extractor route. Keep existing media/thumbnail differences.
3. Follow src/media-queue.cpp, src/playlist-metadata.cpp and src/playlist-import.cpp: source-kind isolation, normalized metadata without rendition URLs, validated thumbnails, exact collection extractor/key, availability and both persisted queue limits (entry count and serialized JSON size). Streaming Audio selects dedicated audio, never video fallback.
4. Trace selected formats and transport into src/plugin.cpp. For supported finite HLS, normalize and validate before slicing, preserve VodClock rebasing and segment seek rules. Under proxy mode follow docs/runtime-setup.md and existing loopback/explicit no_proxy contract; reject unsupported routes rather than bypassing proxy. Preserve encoded signed URLs (single multi-argument QString::arg where needed). Classify extractor diagnostics; never surface raw stderr or persist signed URLs.
5. Inspect and extend provider-registry-test.cpp's frozen routes and host decisions deliberately; justify any changed expectation, including negative cases and unrelated provider isolation. Run resolver, queue, playlist, playlist-import and provider-registry tests and the full configured CTest suite. Exercise the affected real public provider in an isolated libobs smoke per docs/architecture.md and the actual tests/obs-youtube-smoke.cpp flags. Separate routing coverage from live playback and collection qualification.

Done: the intended public provider route works with exact isolation and bounded media handling; negative cases stay rejected and live claims match evidence.

See SOURCES.md and EVALS.md.
