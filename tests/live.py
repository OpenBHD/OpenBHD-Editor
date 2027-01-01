"""Live MCP checks. Runs on a private SDL dummy display unless given an isolated X11 server."""
import base64
import json
import os
from pathlib import Path
import struct
import subprocess
import sys
import tempfile

exe, game = sys.argv[1:3]
interactive = "--isolated-x11" in sys.argv
with tempfile.TemporaryDirectory() as root:
    env = dict(os.environ, SDL_AUDIO_DRIVER="dummy", HOME=root, XDG_DATA_HOME=root,
               XDG_CONFIG_HOME=root, SDL_VIDEO_DRIVER="x11" if interactive else "dummy")
    with subprocess.Popen([exe, "--mcp-live", game, "BH01", root], env=env, text=True,
                          stdin=subprocess.PIPE, stdout=subprocess.PIPE) as client:
        def rpc(method, **params):
            print(json.dumps(dict(jsonrpc="2.0", method=method, id=3, params=params)),
                  file=client.stdin, flush=True)
            return json.loads(client.stdout.readline())

        def call(tool, error=None, **args):
            response = rpc("tools/call", name=tool, arguments=args)
            if error is not None:
                assert response["error"]["code"] == error, response
                return
            assert "result" in response, (tool, response)
            content = response["result"]["content"][0]
            if content["type"] == "image":
                return base64.b64decode(content["data"], validate=True)
            return json.loads(content["text"])

        def key(shortcut):
            subprocess.run(["xdotool", "key", shortcut], check=True)

        try:
            rpc("initialize", protocolVersion="2025-06-18", capabilities={},
                clientInfo={"name": "live-test", "version": "1"})
            tools = {t["name"] for t in rpc("tools/list")["result"]["tools"]}
            assert "editor_capture" in tools
            assert call("editor_status")["live"]
            before = call("editor_capture")
            assert struct.unpack(">II", before[16:24]) == (1440, 900)
            call("viewport_camera", top=True)
            assert before != call("editor_capture")
            assert struct.unpack(">II", call("viewport_capture")[16:24]) == (960, 540)
            assert call("viewport_layout")["mode"] == "single"
            call("viewport_camera", pane="second", error=-32602)
            call("viewport_layout", percent=91, error=-32602)
            call("viewport_layout", mode="map", swap=True, error=-32602)
            assert call("viewport_layout")["mode"] == "single"
            layout = call("viewport_layout", mode="dual", reverse=True, percent=42,
                          minimap=True, size=201, corner=2)
            assert layout["reverse"] and layout["percent"] == 42 and layout["size"] == 201
            selected = call("editor_status")["selected"]
            main = call("viewport_camera")
            second = call("viewport_camera", pane="second", yaw=71, pitch=35, top=False)
            assert call("viewport_camera") == main and second["yaw"] == 71
            assert call("viewport_capture", pane="second") != call("viewport_capture")
            assert call("editor_status")["selected"] == selected
            call("viewport_layout", swap=True)
            assert call("viewport_camera") == second
            call("viewport_layout", mode="single", minimap=False)
            call("viewport_capture", pane="second", error=-32602)
            assert not call("editor_status")["dirty"]
            first = call("object_inspect", index=1)
            call("object_update", index=1, x=first["x"]+5)
            assert call("editor_status")["dirty"]
            call("mission_new", code="TS03", title="Blocked", error=-32602)
            if interactive:
                window = subprocess.check_output(
                    ["xdotool", "search", "--sync", "--onlyvisible", "--pid", str(client.pid)], text=True, timeout=10
                ).splitlines()[-1]
                subprocess.run(["xdotool", "windowfocus", window], check=True)
                key("ctrl+z")
                assert call("object_inspect", index=1)["x"] == first["x"]
                key("ctrl+e")
                call("object_delete", index=1, error=-32002)
                call("viewport_layout", mode="dual", error=-32002)
                key("Escape")
            else:
                call("history_undo")
            assert not call("editor_status")["dirty"]
            blank = call("mission_new", code="TS03", title="Field exercise")
            assert blank["objects"] == 1
            assert call("script_read")["text"] == ""
            assert len(call("mission_starts", count=4)["starts"]) == 4
            assert call("editor_status")["coop"]
            row = [1, 0, 65536, 0, 65536, 0, 0, 0]
            call("area_update", index=0, record=row)
            assert call("area_inspect", index=0)["record"] == row
            templates = call("library_list", limit=100)["objects"]
            template = next(t for t in templates if t["type"] != 6001)
            call("object_place", index=template["index"], x=105, y=-1612)
            assert call("terrain_paint", x=105, y=-1612, radius=5, color=0x669966)["changed"]
            call("mission_save", name="FieldTest")
            assert (Path(root) / "FieldTest/TS03.land").is_file()
            assert not call("editor_status")["dirty"]
            if interactive:
                # Keep stdin open while the user closes the app.
                key("ctrl+q")
            else:
                client.stdin.close()
            assert client.wait(timeout=6) == 0
        finally:
            if client.poll() is None:
                client.kill()
print("Live editor camera, mission, area, terrain, copy and shutdown passed")
