"""Check BMS waypoint and arrival orders against a private campaign session."""
import json
import os
import subprocess
import sys
import tempfile

exe, game = sys.argv[1:3]
with tempfile.TemporaryDirectory() as tmp:
    env = dict(os.environ, OPENBHD_MCP_TOOLS="route,history,event")
    with subprocess.Popen([exe, "--mcp-edit", game, "BH01", tmp], env=env, text=True,
                          stdin=subprocess.PIPE, stdout=subprocess.PIPE) as client:
        def rpc(method, **params):
            print(json.dumps(dict(jsonrpc="2.0", id=1, method=method, params=params)),
                  file=client.stdin, flush=True)
            return json.loads(client.stdout.readline())

        def call(name, reject=False, **arguments):
            reply = rpc("tools/call", name=name, arguments=arguments)
            if reject:
                assert reply["error"]["code"] == -32602
                return
            return json.loads(reply["result"]["content"][0]["text"])

        try:
            rpc("initialize", protocolVersion="2025-06-18", capabilities={},
                clientInfo={"name": "routes", "version": "1"})
            names = {row["name"] for row in rpc("tools/list")["result"]["tools"]}
            assert {"route_inspect", "route_settings", "route_arrival"} <= names
            assert any(r["route"] == 4 for r in call("route_inspect")["routes"])
            call("route_inspect", reject=True, route=125)
            before = call("route_inspect", route=4)
            indices = [point["number"] for point in before["points"]]
            assert indices == sorted(indices) and len(indices) >= 2
            index = before["points"][0]["index"]
            call("route_settings", index=index, radius=11, loop=not before["loop"])
            after = call("route_inspect", route=4)
            assert after["points"][0]["radius"] == 11 and before["loop"] != after["loop"]
            call("history_undo")
            assert call("route_inspect", route=4) == before
            order = dict(index=index, group=False, target=5, speed=35, wait=10)
            result = call("route_arrival", **order)
            assert result["added"] == 2
            call("route_arrival", reject=True, **order)
            call("history_undo")
            call("route_arrival", reject=True, **dict(order, wait=512))
            call("route_arrival", reject=True, **dict(order, speed=0))
            assert call("route_arrival", **dict(order, wait=0, speed=0))["added"] == 1
        finally:
            client.stdin.close()
            client.wait(timeout=12)
print("Private route inspection, editing, undo and speed order checks passed")
