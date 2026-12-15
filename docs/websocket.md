# WebSocket requests

[Back to overview](../README.md)

The historical request name `SubmitVideo` is unchanged. The selected source determines which providers are accepted. Audio-mode requests and TikTok-specific remote requests still need dedicated live qualification.

Uses OBS WebSocket 5.x's existing authenticated server and
`CallVendorRequest`, vendor name `streaming-media`. No additional server,
port, or automatic WebSocket configuration changes. OBS WebSocket API
headers are needed at build time; local playback still works if the runtime
WebSocket module is absent.

Enable **Accept WebSocket video requests** in the target source properties.
This is off by default. Only authenticated, trusted integrations should have
OBS WebSocket credentials. Do not expose the OBS control socket to viewers:
a chat bot should enforce its own request permissions, rate limits and
moderation before sending requests. **SubmitVideo** only appends to the
upcoming queue. If auto-advance is enabled, those entries can subsequently
play.

For trusted broadcaster integrations, separately enable **Allow trusted
WebSocket playback and queue controls** (`remote_controls`). Both
`remote_requests` and `remote_controls` must be enabled for the
mutating vendor requests. Both default to off. Permissions are checked
at admission and again when the source processes the command. Existing
submission-only integrations do not gain moderation privileges.
These flags govern this vendor API, not generic OBS WebSocket privileges;
OBS credentials already grant broad OBS access. Do not give them to viewers.

| Vendor request | Request data | Response data |
| --- | --- | --- |
| ListSources | none | status, sources (sourceUuid, sourceName, acceptRequests, acceptControls) |
| SubmitVideo | sourceUuid, url | status, requestId if pending |
| GetRequestStatus | sourceUuid, requestId | status |
| GetQueue | sourceUuid | status, currentUrl, items, acceptRequests, acceptControls, autoAdvance |
| GetPlaybackHealth | sourceUuid | status, phase, sampleAgeMs, progressAgeMs, recoveryAttempts, episodes, observedMs, currentMs, queuedUs, overflowDrops |
| ControlPlayback | sourceUuid, action | status, requestId if pending |
| ModifyQueue | sourceUuid, op, expectedItems, row/target as applicable | status, requestId if pending |

Example using an already authenticated obs-websocket-js client:

```js
const { responseData: sources } = await obs.call("CallVendorRequest", {
  vendorName: "streaming-media", requestType: "ListSources",
});
const target = sources.sources.find(s => s.acceptRequests);
if (!target) throw new Error("No enabled Streaming Media source");
const { responseData: receipt } = await obs.call("CallVendorRequest", {
  vendorName: "streaming-media", requestType: "SubmitVideo",
  requestData: { sourceUuid: target.sourceUuid, url: "https://youtu.be/jNQXAC9IVRw" },
});
```

A `pending` receipt means the source accepted the command for processing;
poll `GetRequestStatus` using its requestId and the same sourceUuid to confirm
`queued`, `duplicate`, `queue_full`, `disabled` or `invalid_url`.
Immediate failures also include `busy`, `source_not_found`, and
`unavailable`. An expired or unknown receipt returns `unknown_request`.
Receipts are bounded in memory and not persisted. Queue entries persist in the scene collection. Canonical media URLs deduplicate supported aliases and exclude the
current item; the remote interface does not accept arbitrary media URLs or
arbitrary load commands. Queue limits: 100 upcoming entries and 100,000 serialized JSON characters per source; pending commands: 64. Either queue capacity limit returns `queue_full` without evicting admitted entries.

### Trusted controls

`ControlPlayback` accepts only `play`, `pause`, `stop`, `next`,
`restart`, `auto_advance_on`, and `auto_advance_off`. It cannot load an
arbitrary URL. `ModifyQueue` accepts `remove` (integer `row`), `move`
(integer `row` and `target`), or `clear`. Indices are zero-based.
All three edits require `expectedItems`, the exact ordered `items`
array of objects with URL fields returned by GetQueue. Fetch again and
ask the controller to re-evaluate the operation if the receipt is
`stale`; do not blindly retry a stale index.

These operations use the existing bounded source command queue. Poll
GetRequestStatus for `applied`, `stale`, `disabled`, `invalid` or
`busy` after admission. Applied confirms that the source processed the
command, not that a provider successfully resolved or playback resumed.
A transport action may be busy if an earlier selection in the same batch
is being committed. A later manual command may supersede an earlier one.
GetPlaybackHealth is read-only, available without either source opt-in
to existing authenticated clients. It returns only diagnostic fields
from the unified source receipt; a crossing transport transition can
return `unavailable`. Negative ages and buffering fields denote unknown
or not applicable, as with the local health procedures. No new
authentication system or network listener is introduced.

`tests/websocket-smoke.py` exercises a disposable OBS profile with an empty
Streaming Media source and a password-protected WebSocket server. Pass the
isolated profile's obs-websocket config.json path; never use the active
production profile for this smoke (it changes that source's test settings).
For a fresh empty disposable profile, the optional `--create-fixture`
flag creates the isolated test source. Linux OBS authenticated smoke
qualification covers discovery, submission, separate opt-ins, read-only
health, invalid/stale edits, reorder/remove/clear, Auto advance, Next,
Stop and Play/Pause/Restart dispatch. The test uses a synthetic failing
extractor for transport; it does not demonstrate successful provider
playback under the remote moderation commands. Other platforms and exhaustive
concurrent permission/transport interleavings remain unqualified.
