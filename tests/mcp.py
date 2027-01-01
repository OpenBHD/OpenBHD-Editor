"""Run against a local engine-enabled editor and an owned installation."""
import base64
import json
import struct
import subprocess
import sys
import tempfile
from pathlib import Path


def request(method, **params):
    requests.append(dict(jsonrpc="2.0", id=len(requests), method=method, params=params))


requests = []
request("tools/list")
request("initialize", protocolVersion="2025-06-18", capabilities={},
        clientInfo={"name": "test", "version": "1"})
request("tools/list")
request("tools/call", name="mission_inspect")
request("tools/call", name="mission_objects", arguments={"offset": 1, "limit": 2})
request("tools/call", name="viewport_camera", arguments={"index": 1, "top": True})
request("tools/call", name="mission_validate")
request("tools/call", name="mission_objects", arguments={"limit": 101})
request("tools/call", name="viewport_capture", arguments={"path": "unsafe"})
request("tools/call", name="viewport_capture")
request("tools/call", name="mission_save")
request("tools/call", name="mission_trace", arguments={"seconds": 1, "ssn": 5})
request("tools/call", name="playtest_capture", arguments={"seconds": 1})
request("tools/call", name="benchmark", arguments={"width": 320, "height": 180,
        "frames": 10, "warmup": 1, "skip": 2, "enhanced": False})
request("tools/call", name="benchmark", arguments={"frames": 301})
request("tools/call", name="benchmark", arguments={"enhanced": 1})
request("tools/call", name="mission_trace", arguments={"seconds": 31})
request("tools/call", name="playtest_capture", arguments={"start": 0})
request("ping")
lines = [json.dumps(r) for r in requests]
lines.insert(2, '{"jsonrpc":"2.0","method":"notifications/initialized"}')
data = "\n".join(lines) + "\n"
result = subprocess.run([sys.argv[1], "--mcp", sys.argv[2], "BH01"], input=data,
                        text=True, capture_output=True, check=True, timeout=40)
r = [json.loads(line) for line in result.stdout.splitlines()]
assert [a["id"] for a in r] == list(range(len(requests)))
assert r[0]["error"]["code"] == -32600
for i in [7, 8, 10, 14, 15, 16, 17]:
    assert r[i]["error"]["code"] == -32602
assert r[-1]["result"] == {}


def content(i):
    return json.loads(r[i]["result"]["content"][0]["text"])


assert content(3)["code"] == "BH01"
assert len(content(4)["objects"]) == 2
assert content(5)["index"] == 1 and content(5)["top"]
assert content(6)["playerStarts"] > 0
if any(t["name"] == "viewport_capture" for t in r[2]["result"]["tools"]):
    payload = r[9]["result"]["content"][0]
    png = base64.b64decode(payload["data"], validate=True)
    assert png[:8] == b"\x89PNG\r\n\x1a\n"
    assert struct.unpack(">II", png[16:24]) == (960, 540)
    print("PNG capture passed")
    playtest = base64.b64decode(r[12]["result"]["content"][0]["data"], validate=True)
    assert playtest != png and struct.unpack(">II", playtest[16:24]) == (960, 540)
trace = content(11)
assert trace["code"] == "BH01" and trace["ssn"] == 5
assert trace["samples"][0]["seconds"] == 0
assert trace["samples"][-1]["seconds"] == 1
assert "watched" in trace["samples"][-1] and "objectiveMasks" in trace["samples"][-1]
assert len(trace["changes"]) <= 512 and trace["input"] == "neutral"
bench = content(13)
assert bench["measured"] == len(bench["trace"]) == 10
assert bench["skipped"] == 2 and bench["warmed"] == 1
assert bench["trace"][0]["seconds"] == .2
assert bench["meanFps"] >= bench["low1Fps"] > 0
assert bench["frameMs"]["p95"] <= bench["frameMs"]["max"]
assert bench["passesMs"]["geometry"]["mean"] >= 0
assert len(bench["budgets"]) == 5 and len(bench["slowest"]) == 5
assert bench["geometry"]["triangles"] > 0
print("Read-only MCP checks passed")

assert not content(3)["editable"]
assert all(tool["annotations"]["readOnlyHint"] for tool in r[2]["result"]["tools"])
exe, game = sys.argv[1:3]
blocked = subprocess.run([exe, "--mcp-edit", game, "BH01", game], input="",
                         capture_output=True, text=True, timeout=40)
assert blocked.returncode == 1
with tempfile.TemporaryDirectory() as root:
    folder = Path(root)
    with subprocess.Popen([exe, "--mcp-edit", game, "BH01", root], stdin=subprocess.PIPE,
                          stdout=subprocess.PIPE, text=True) as client:
        def rpc(method, **params):
            msg = dict(jsonrpc="2.0", id=1, method=method, params=params)
            print(json.dumps(msg), file=client.stdin, flush=True)
            return json.loads(client.stdout.readline())

        def call(tool, bad=False, **kwargs):
            response = rpc("tools/call", name=tool, arguments=kwargs)
            if bad:
                assert "error" in response, (tool, response)
                return
            assert "result" in response, (tool, response)
            return json.loads(response["result"]["content"][0]["text"])

        rpc("initialize", protocolVersion="2025-06-18", capabilities={},
            clientInfo={"name": "test", "version": "1"})
        assert call("editor_status")["editable"]
        assert call("object_list", type=6001)["total"] > 0
        first = call("object_inspect", index=1)
        ssn = first["ssn"]
        call("object_inspect", bad=True, index=1, ssn=ssn)
        call("object_delete", bad=True)
        call("object_update", bad=True, index=1000000, z=30)
        call("object_property", bad=True, index=1, property="group", value=128)
        call("event_update", bad=True, index=0, actions=[[1]])
        call("event_update", bad=True, index=0, actions=[[2**31] * 8])
        call("history_undo", bad=True)
        for name in ["../escape", "a/b", "", "a.bms", "nul\0x", "a"*49]:
            call("mission_save", bad=True, name=name)
        assert not any(folder.iterdir())
        call("mission_save", name="baseline")
        path = folder / "baseline" / "BH01.bms"
        original = path.read_bytes()
        assert path.with_suffix(".bms.base").read_bytes() == b"BH01"
        assert call("viewport_focus", index=1)["index"] == 1
        moved = call("object_update", index=1, x=first["x"] + 1)
        assert moved["x"] == first["x"] + 1
        assert call("editor_status")["dirty"]
        call("mission_save", bad=True, name="baseline")
        assert path.read_bytes() == original
        call("mission_save", name="modified")
        assert (folder / "modified" / "BH01.bms").read_bytes() != original
        call("history_undo")
        assert first == call("object_inspect", index=1)
        call("history_redo")
        assert moved == call("object_inspect", index=1)
        call("history_undo")
        assert call("object_property", index=1, property="group", value=20)["group"] == 20
        call("history_undo")
        event = call("event_inspect", index=0)
        new = call("event_update", index=0, actions=event["actions"] + [[0]*8])
        assert len(new["actions"]) == len(event["actions"]) + 1
        call("history_undo")
        assert call("event_inspect", index=0) == event
        call("object_copy", index=1)
        for tool in ["object_paste", "object_duplicate"]:
            params = {} if tool == "object_paste" else {"index": 1}
            pasted = call(tool, dx=4, **params)
            assert pasted["x"] == first["x"] + 4
            assert call("object_inspect", ssn=pasted["ssn"]) == pasted
            call("object_delete", ssn=pasted["ssn"])
            call("history_undo")
            call("history_undo")
        call("mission_save", name="restored")
        assert (folder / "restored" / "BH01.bms").read_bytes() == original
        script = call("script_read", start=1, count=1)
        assert call("script_replace", revision=script["revision"], text="café")["bytes"] == 4
        call("script_replace", bad=True, revision=script["revision"], text="stale")
        assert call("script_read")["text"] == "café"
        point = dict(x=first["x"], y=first["y"])
        water = call("terrain_inspect", **point)["water"]
        assert call("water_set", height=water+1)["changed"]
        assert call("terrain_undo")["water"] == water
        assert call("terrain_redo")["water"] == water+1
        assert call("terrain_sculpt", radius=3, delta=2, **point)["changed"]
        before = call("editor_status")
        timed = call("benchmark", width=320, height=180, frames=10, warmup=0, enhanced=True)
        assert timed["waterMetres"] == water+1 and timed["landBytes"] > 12
        assert before == call("editor_status")
        call("mission_save", name="terrain")
        assert (folder / "terrain" / "BH01.wac").read_bytes() == b"caf\xe9"
        assert (folder / "terrain" / "BH01.land").stat().st_size > 12
        assert not call("editor_status")["dirty"]
        call("mission_new", code="TS06", title="Marker test")
        location = dict(x=100, y=200, z=3)
        call("marker_place", bad=True, kind="spawn", slot=3, **location)
        spawn = call("marker_place", kind="spawn", slot=2, heading=-40, **location)
        assert spawn["type"] == 6001 and spawn["heading"] == -40
        call("history_undo")
        assert call("mission_validate")["playerStarts"] == 1
        call("marker_place", bad=True, kind="waypoint", **location)
        wp = call("marker_place", kind="waypoint", route=1, loop=True, radius=9, **location)
        assert wp["loop"] and wp["radius"] == 9 and wp["waypoint"] == 0
        mark = call("marker_place", kind="destination", number=17, effect="smoke", **location)
        assert mark["effect"] == "smoke" and mark["waypoint"] == 17
        call("marker_place", bad=True, kind="destination", number=17, **location)
        call("marker_place", bad=True, kind="destination", number=18, effect="x"*32, **location)
        client.stdin.close()
        assert client.wait(timeout=5) == 0
print("MCP edit, event, history, selection and save checks passed")
