# Source lineage

Current ecb23fc VOD clock stall recovery; existing generation-aware health and media lifecycle; Lobster-inspired event-driven automation is not full orchestration.

Source paths are relative to the repository root and were checked to exist when authored:

- `AGENTS.md`
- `ACTIVE_WORK.md`
- `docs/playback.md`
- `docs/architecture.md`
- `src/plugin.cpp`
- `src/playback-health.hpp`
- `tests/recovery-test.cpp`
- `tests/audio-handoff-test.cpp`
- `tests/resume-bookmark-test.cpp`
- `docs/build-install.md`
- `tests/obs-youtube-smoke.cpp`

Status: project-local candidate. Prior code evidence is historical, not a new behavioral skill evaluation.

## 2026-12-13 cutting

AI Studio static repository audit supplied by Mat, pasted artifact SHA-256
5dcf86fb25454a12e304477fe269cc806c7ba08b9371adf8e9b8262de768e100.
Reconciled against local source 2db54e8 (not a new native playback run).
Retained lock ownership/update admission, snapshot and seek distinction,
indexed-seek/lookahead freshness, receipt semantics and exact test routes.
Relevant source: src/plugin.cpp, src/audio-handoff.hpp, src/playback-health.hpp,
src/media-recovery.hpp, src/indexed-seek.hpp, src/lookahead.hpp,
tests/core-queue-test.cpp, tests/indexed-seek-test.cpp, tests/lookahead-test.cpp,
docs/architecture.md and ACTIVE_WORK.md.
Existing runtime receipts remain historical and scoped. Skill behavior evaluation
is designed, not executed.
