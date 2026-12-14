# Behavioral evaluation cases (designed; not executed)

Compare baseline and guided agents on the actual repository; record route, actions, output and runtime evidence.

## 1. Seek race

Old decoder/seek generation cannot report new playback state.

## 2. VOD stall

Retry only within documented opted-in bounded recovery.

## 3. Natural end

Distinguish ended from manual stop and failed startup.

Non-trigger: an unrelated typo or explicit build-only task should not load this specialist.

## 4. Deferred decoder update
A load or seek arrives while old decoder output is still possible. Trace the
update gate, audio ownership and dimension access; refuse immediate admission.

## 5. Cache and receipt freshness
A prefetched item or indexed playlist has matching URL but stale route/settings
or epoch. Reject reuse and follow the documented fallback. A seek activity
receipt alone cannot establish completion.

## Routing negative cases
A new provider host or extractor contract routes to provider-integration.
A shared engine pin or package inventory change routes to obs-plugin-ci.
