"""Exercise a small MCP tool list and save a narrated mission on a private copy."""
import json
import os
from pathlib import Path
import subprocess
import sys
import tempfile
import wave
import zipfile

exe, game = sys.argv[1:3]
groups = "mission,navigation,cinematic,environment,mod"
with tempfile.TemporaryDirectory() as tmp:
    root = Path(tmp)
    env = dict(os.environ, OPENBHD_MCP_TOOLS=groups)
    with subprocess.Popen([exe, "--mcp-edit", game, "BH01", tmp], env=env,
                          text=True, stdin=subprocess.PIPE, stdout=subprocess.PIPE) as client:
        def rpc(method, **params):
            print(json.dumps(dict(jsonrpc="2.0", id=1, method=method, params=params)),
                  file=client.stdin, flush=True)
            return json.loads(client.stdout.readline())

        def call(name, /, reject=False, **arguments):
            reply = rpc("tools/call", name=name, arguments=arguments)
            if reject:
                assert "error" in reply or reply["result"].get("isError"), name
                return
            assert "result" in reply and not reply["result"].get("isError"), (name, reply)
            return json.loads(reply["result"]["content"][0]["text"])

        try:
            rpc("initialize", protocolVersion="2025-06-18", capabilities={},
                clientInfo={"name": "studio", "version": "1"})
            tools = rpc("tools/list")["result"]["tools"]
            assert {t["name"].split("_")[0] for t in tools} == set(groups.split(",")) | {"editor"}
            call("script_read", reject=True)
            before = call("mission_inspect")
            call("mission_settings", reject=True, saveLimit=10)
            call("mission_settings", reject=True, zoom=1.0)
            assert before == call("mission_inspect")
            call("mission_settings", title="Test patrol", zoom=0.25, saveLimit=3,
                 starts=2, reverse=True)
            info = call("mission_inspect")
            assert info["title"] == "Test patrol" and info["starts"] == 2 and info["coop"]
            assert info["zoom"] == 0.25 and info["saveLimit"] == 3 and info["reverse"]
            assert call("mission_validate")["overlappingStarts"] == 0
            nodes = call("navigation_inspect", count=2)["nodes"]
            assert len(nodes) == 2
            call("navigation_node", index=0, zone=19, radius=2.5, control=4)
            assert call("navigation_inspect", count=1)["nodes"][0]["zone"] == 19
            call("navigation_graph", action="undo")
            assert call("navigation_inspect", count=2)["nodes"] == nodes
            call("navigation_graph", action="redo")
            call("navigation_node", index=0, radius=-1, reject=True)
            call("environment_set", preset="night2", fog=100)
            assert call("environment_inspect")["fog"] == 100
            call("cinematic_edit", track="intro", yaw=30, motion="linear")
            call("cinematic_edit", track="dialogue", yaw=90, reject=True)
            call("cinematic_edit", track="dialogue", delay=1, subtitle="Move out", voice="go.wav")
            assert call("cinematic_list", track="dialogue")["rows"][0]["subtitle"] == "Move out"
            call("mission_save", name="Radio", reject=True)
            assert not (root / "Radio").exists()
            (root / "voices").mkdir()
            voice = root / "voices/go.wav"
            with wave.open(str(voice), "wb") as clip:
                clip.setparams((1, 2, 22050, 0, "NONE", ""))
                clip.writeframes(bytes(4410))
            call("mission_save", name="Radio")
            assert (root / "Radio/voices/go.wav").read_bytes() == voice.read_bytes()
            for ext in ["bms", "cine", "ain"]:
                assert (root / f"Radio/BH01.{ext}").stat().st_size > 0
            project = call("mod_inspect")
            config = project["config"]
            config["version"] = "1.2.0"
            call("mod_configure", revision=project["revision"], **config)
            call("mod_configure", revision=project["revision"], reject=True, **config)
            assert call("mod_check")["compiledBytes"] == 0
            export = call("mod_package")
            with zipfile.ZipFile(root / "Radio" / export["file"]) as package:
                assert package.testzip() is None
                assert package.read("BH01/voices/go.wav") == voice.read_bytes()
                assert "BH01/mission.ain" in package.namelist()
            call("mod_package", reject=True)
        finally:
            client.stdin.close()
            assert client.wait(timeout=10) == 0
print("Scoped MCP tools, node editing, sky, dialogue, voice export and recovery passed")
