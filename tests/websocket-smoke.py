"""Run against an isolated OBS profile configured with a fresh test password."""
import base64
import hashlib
import json
import sys
import time
import uuid
from pathlib import Path

import websocket

config = json.loads(Path(sys.argv[1]).read_text())
port = config["server_port"]
password = config["server_password"]
for attempt in range(30):
    try:
        ws = websocket.create_connection(f"ws://127.0.0.1:{port}", timeout=3)
        break
    except OSError:
        time.sleep(1)
else:
    raise RuntimeError("isolated server unavailable")

def b64hash(s):
    return base64.b64encode(hashlib.sha256(s.encode()).digest()).decode()

hello = json.loads(ws.recv())
auth = hello["d"]["authentication"]
ws.send(json.dumps({"op": 1, "d": {"rpcVersion": 1, "authentication": b64hash(b64hash(password+auth["salt"])+auth["challenge"]), "eventSubscriptions": 0}}))
assert json.loads(ws.recv())["op"] == 2

def call(kind, data):
    rid = str(uuid.uuid4())
    ws.send(json.dumps({"op": 6, "d": {"requestType": kind, "requestId": rid, "requestData": data}}))
    while True:
        msg = json.loads(ws.recv())
        if msg["op"] == 7 and msg["d"]["requestId"] == rid:
            reply = msg["d"]
            assert reply["requestStatus"]["result"], reply["requestStatus"]
            return reply.get("responseData", {})

def vendor(kind, **data):
    return call("CallVendorRequest", {"vendorName": "streaming-media", "requestType": kind, "requestData": data})["responseData"]

def result(receipt):
    for _ in range(30):
        status = vendor("GetRequestStatus", sourceUuid=source, requestId=receipt)["status"]
        if status != "pending":
            return status
        time.sleep(0.1)
    raise RuntimeError("request did not complete")

if "--create-fixture" in sys.argv[2:]:
    assert not vendor("ListSources")["sources"], "test profile must be empty"
    scene = call("GetCurrentProgramScene", {})["currentProgramSceneName"]
    call("CreateInput", {"sceneName": scene, "inputName": "Isolated streaming test",
                         "inputKind": "streaming_media_youtube", "inputSettings": {},
                         "sceneItemEnabled": True})

sources = vendor("ListSources")["sources"]
assert len(sources) == 1, sources
source = sources[0]["sourceUuid"]
name = sources[0]["sourceName"]
assert not sources[0]["acceptRequests"]
url = "https://youtu.be/jNQXAC9IVRw"
assert vendor("SubmitVideo", sourceUuid=source, url=url)["status"] == "disabled"
assert vendor("SubmitVideo", sourceUuid="nonexistent", url=url)["status"] == "source_not_found"
call("SetInputSettings", {"inputName": name, "inputSettings": {"remote_requests": True}, "overlay": True})
assert vendor("SubmitVideo", sourceUuid=source, url="https://example.org/video")["status"] == "invalid_url"
receipt = vendor("SubmitVideo", sourceUuid=source, url=url)
assert receipt["status"] == "pending", receipt
assert result(receipt["requestId"]) == "queued"
dup = vendor("SubmitVideo", sourceUuid=source, url="https://www.youtube.com/watch?v=jNQXAC9IVRw&t=2")
assert result(dup["requestId"]) == "duplicate"
snapshot = vendor("GetQueue", sourceUuid=source)
assert snapshot["items"] == [{"url":"https://www.youtube.com/watch?v=jNQXAC9IVRw"}], snapshot
assert snapshot["currentUrl"] == "" and not snapshot["autoAdvance"]
call("SetInputSettings", {"inputName": name, "inputSettings": {"remote_requests": False}, "overlay": True})
assert vendor("SubmitVideo", sourceUuid=source, url="https://youtu.be/aqz-KE-bpKQ")["status"] == "disabled"
health = vendor("GetPlaybackHealth", sourceUuid=source)
assert health["status"] == "ok" and isinstance(health["phase"], str), health
assert all(isinstance(health[key], int) for key in ("sampleAgeMs", "progressAgeMs", "episodes", "queuedUs"))
def control(action):
    return vendor("ControlPlayback", sourceUuid=source, action=action)
def edit(op, items, **args):
    return vendor("ModifyQueue", sourceUuid=source, op=op, expectedItems=items, **args)
def applied(receipt):
    assert receipt["status"] == "pending", receipt
    assert result(receipt["requestId"]) == "applied", receipt
assert control("stop")["status"] == "disabled"
call("SetInputSettings", {"inputName": name, "inputSettings": {"remote_requests": True}, "overlay": True})
assert not vendor("GetQueue", sourceUuid=source)["acceptControls"]
assert control("next")["status"] == "disabled"
call("SetInputSettings", {"inputName": name, "inputSettings": {"remote_controls": True}, "overlay": True})
assert vendor("GetQueue", sourceUuid=source)["acceptControls"]
assert control("load")["status"] == "invalid"
stale_remove = edit("remove", [], row=0)
assert result(stale_remove["requestId"]) == "stale"
stale = edit("clear", [])
assert result(stale["requestId"]) == "stale"
receipt = vendor("SubmitVideo", sourceUuid=source, url="https://youtu.be/aqz-KE-bpKQ")
assert result(receipt["requestId"]) == "queued"
items = vendor("GetQueue", sourceUuid=source)["items"]
assert len(items) == 2
assert edit("move", items, row=0, target=100)["status"] == "invalid"
assert edit("remove", items, row=0.5)["status"] == "invalid"
applied(edit("move", items, row=0, target=1))
items2 = vendor("GetQueue", sourceUuid=source)["items"]
assert items2 == items[::-1]
applied(edit("remove", items2, row=1))
applied(control("auto_advance_on"))
assert vendor("GetQueue", sourceUuid=source)["autoAdvance"]
applied(control("auto_advance_off"))
applied(control("next"))
assert vendor("GetQueue", sourceUuid=source)["currentUrl"] == items2[0]["url"]
applied(control("stop"))
assert vendor("GetQueue", sourceUuid=source)["items"] == []
assert result(control("next")["requestId"]) == "invalid"
# The isolated extractor deliberately fails. Verify transport admission
# and completion, not successful decoding, for these three actions.
applied(control("play"))
applied(control("pause"))
applied(control("restart"))
applied(control("stop"))

receipt = vendor("SubmitVideo", sourceUuid=source, url=url)
assert result(receipt["requestId"]) == "queued"
applied(edit("clear", vendor("GetQueue", sourceUuid=source)["items"]))
call("SetInputSettings", {"inputName": name, "inputSettings": {"remote_controls": False, "remote_requests": False}, "overlay": True})
assert control("stop")["status"] == "disabled"
assert vendor("GetPlaybackHealth", sourceUuid=source)["status"] == "ok"
print("WEBSOCKET PASS: auth, discovery, submission, health, separate opt-ins, stale queue, reorder, remove, clear, autoplay, next, stop, disable")
ws.close()
