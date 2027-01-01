"""Run against a local engine-enabled editor and an owned installation."""
import base64
import json
import struct
import subprocess
import sys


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
request("ping")
lines = [json.dumps(r) for r in requests]
lines.insert(2, '{"jsonrpc":"2.0","method":"notifications/initialized"}')
data = "\n".join(lines) + "\n"
result = subprocess.run([sys.argv[1], "--mcp", sys.argv[2], "BH01"], input=data,
                        text=True, capture_output=True, check=True, timeout=40)
r = [json.loads(line) for line in result.stdout.splitlines()]
assert [a["id"] for a in r] == list(range(len(requests)))
assert r[0]["error"]["code"] == -32600
for i in [7, 8, 10]:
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
print("Read-only MCP checks passed")
