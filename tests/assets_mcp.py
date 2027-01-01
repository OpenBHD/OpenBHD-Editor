"""Exercise private asset tools against an engine-enabled editor. No media playback."""
import base64
import json
import os
from pathlib import Path
import shutil
import struct
import subprocess
import sys
import tempfile
import wave

exe, game = sys.argv[1:3]
fbx = Path(sys.argv[3]) if len(sys.argv) > 3 else None


def rpc(method, **params):
    packet = dict(jsonrpc="2.0", id=1, method=method, params=params)
    print(json.dumps(packet), file=client.stdin, flush=True)
    return json.loads(client.stdout.readline())


def call(tool, bad=False, **args):
    reply = rpc("tools/call", name=tool, arguments=args)
    if bad:
        assert reply["error"]["code"] == -32602, (tool, args, reply)
        return
    assert "result" in reply, (tool, args, reply)
    data = reply["result"]["content"][0]
    if tool == "asset_capture":
        png = base64.b64decode(data["data"], validate=True)
        assert png[:8] == b"\x89PNG\r\n\x1a\n"
        assert struct.unpack(">II", png[16:24]) == (1024, 640)
        return png
    return json.loads(data["text"])


with tempfile.TemporaryDirectory() as temp:
    root = Path(temp)
    inputs = root / "inputs"
    inputs.mkdir(mode=0o700)
    geometry = b"v 0 0 0\nv 1 0 0\nv 0 1 0\nf 1 2 3\n"
    (inputs / "tile.obj").write_bytes(geometry)
    (inputs / "corrupt.obj").write_bytes(b"f 1 2 3")
    if fbx:
        shutil.copyfile(fbx, inputs / "tile.fbx")
    with wave.open(str(inputs / "voice.wav"), "wb") as output:
        output.setparams((1, 2, 22050, 0, "NONE", ""))
        output.writeframes(b"\0\0" * 22050)
    (inputs / "tile.tga").write_bytes(
        bytes([0, 0, 2] + [0] * 9 + [2, 0, 2, 0, 24, 32]) + bytes(range(12)))
    for flag in ["--mcp", "--mcp-edit"]:
        cmd = [exe, flag, game, "BH01"]
        if flag == "--mcp-edit":
            cmd.append(str(root))
        with subprocess.Popen(cmd, stdin=subprocess.PIPE, stdout=subprocess.PIPE,
                              env={**os.environ, "OPENBHD_MCP_TOOLS": "asset",
                                   "SDL_AUDIO_DRIVER": "dummy"}, text=True) as client:
            rpc("initialize", protocolVersion="2025-06-18", capabilities={},
                clientInfo={"name": "assets", "version": "1"})
            tools = {t["name"]: t for t in rpc("tools/list")["result"]["tools"]}
            if flag == "--mcp":
                assert not any(t.startswith("asset_") for t in tools)
                call("asset_inspect", bad=True, source="tile.obj")
                continue
            assert tools["asset_inspect"]["annotations"]["readOnlyHint"]
            assert not tools["asset_export"]["annotations"]["readOnlyHint"]
            initial = call("editor_status")
            parts = [
                dict(shape="box", size=[2, 1, .5], rotation=[0, 0, 90],
                     position=[1, 0, .25], count=2, step=[0, 3, 0], uv=[.1, .2, .5, .8]),
                dict(shape="lathe", segments=12, size=[1, 2, 3],
                     profile=[[0, 0], [1, 0], [.5, 1], [0, 1]]),
                dict(shape="cone", segments=6, position=[2, 0, 0], orbit=90, count=4),
                dict(shape="cylinder", segments=8),
                dict(shape="plane"), dict(shape="sphere", size=[2, 1, 3])]
            assembled = call("asset_export", name="assembled", parts=parts, glb=True)
            blob = (root / assembled["glb"]).read_bytes()
            magic, version, size, n, kind = struct.unpack_from("<4s4I", blob)
            assert (magic, version, size, kind) == (b"glTF", 2, len(blob), 0x4e4f534a)
            glb = json.loads(blob[20:20+n])
            assert glb["nodes"] == [{"mesh": 0}]
            assert glb["accessors"][0]["count"] == assembled["triangles"] * 3
            assert struct.unpack_from("<3f", blob, 28+n) == (1.5, 0, -1)
            call("asset_export", bad=True, name="animated", primitive="cube", glb=True,
                 keys=[{"frame": 0}])
            assert not (root / "animated").exists()
            assert assembled["parts"] == 6 and assembled["instances"] == 10
            assert assembled["uv"] and assembled["triangles"] == 24+48+48+32+2+528
            recipe = Path(__file__).resolve().parents[1] / "examples" / "water-tower.json"
            tower = call("asset_export", **json.loads(recipe.read_text()))
            assert (tower["instances"], tower["triangles"]) == (75, 4068)
            assert (root / tower["glb"]).is_file()

            def corners(i):
                return call("asset_inspect", source="assembled", face=i)["corners"]
            assert corners(0)[0]["position"] == [1.5, 1, 0]
            assert corners(0)[0]["uv"] == [.1, .2]
            assert corners(12)[0]["position"] == [1.5, 4, 0]
            assert abs(corners(84)[0]["position"][1] - 2) < 1e-7
            for i in [0, 24, 36, 72, 124, 154, 308]:
                a, b, c = corners(i)
                u, v = [[x-y for x, y in zip(p["position"], a["position"])]
                        for p in (b, c)]
                n = a["normal"]
                assert abs(sum(x*x for x in n) - 1) < 1e-7
                assert sum(n[j]*(u[j-2]*v[j-1]-u[j-1]*v[j-2]) for j in range(3)) > 0
            for part in [dict(shape="lathe"), dict(shape="lathe", profile=[[0, 0], [0, 1]]),
                         dict(shape="sphere", count=256, step=[1, 0, 0]),
                         dict(shape="box", size=[1, 0, 1]), dict(shape="box", size=[1, 2]),
                         dict(shape="cone", segments=97), dict(shape="plane", count=2),
                         dict(shape="box", uv=[1, 1, 0, 0]), dict(shape="unknown"),
                         dict(shape="box", script="test")]:
                call("asset_export", bad=True, name="invalid", parts=[part])
            call("asset_export", bad=True, name="invalid", parts=[])
            call("asset_export", bad=True, name="invalid", primitive="cube", parts=parts)
            assert not (root / "invalid").exists()
            if "asset_capture" in tools:
                call("asset_capture", source="assembled")
            maps=call("asset_material",source="tile.tga",name="pbr",metalness=100)
            assert len(maps["maps"])==6 and (root/"pbr"/"orm.tga").read_bytes()[18]==255
            for name in ["pbr","../pbr","CON"]:
                call("asset_material",bad=True,source="tile.tga",name=name)
            call("asset_material",bad=True,source="tile.tga",name="noalpha",heightSource=4)
            call("asset_export",bad=True,name="shortclip",primitive="plane",end=5,keys=[{"frame":6}])
            clip=call("asset_export",name="longclip",primitive="cube",end=3600,fps=60,
                      keys=[{"frame":0,"curve":"smooth"},{"frame":3600,"rotateX":360,"rotateY":90}])
            assert clip["end"]==3600 and clip["fps"]==60
            first=call("asset_inspect",source="longclip",limit=1,frame=900)
            assert first["next"]==1 and first["rotateX"]==56.25
            assert call("asset_inspect",source="longclip",offset=1)["keys"][0]["rotateY"]==90
            probe = call("asset_inspect", source="tile.obj", face=0)
            assert probe["triangles"] == 1 and len(probe["corners"]) == 3
            for source in ("../tile.obj", "C:\\tile.obj", "/etc/passwd", "tile.obj:stream",
                           ".obj", "tile.obj\0", "con.obj", "tile.mtl", "tile..obj",
                           "corrupt.obj", "tile.tga", "inputs", "../", "missing"):
                call("asset_inspect", bad=True, source=source)
            if os.name != "nt":
                (inputs / "link.obj").symlink_to(inputs / "tile.obj")
                (root / "linked").symlink_to(inputs, target_is_directory=True)
                os.link(inputs / "tile.obj", inputs / "hard.obj")
                for source in ("link.obj", "hard.obj", "linked"):
                    call("asset_inspect", bad=True, source=source)
                (inputs / "hard.obj").unlink()
                (root / "linked").unlink()
            for name in ("inputs", "..", "../outside", "a/b", "com1", "reserved.", "x" * 49):
                call("asset_export", bad=True, name=name, primitive="cube")
            for args in ({}, {"face": 1}, {"operation": "erase"},
                         {"keys": [{"frame": 2}, {"frame": 2}]},
                         {"keys": [{"frame": 2, "scale": -1}]},
                         {"keys": [{"frame": 2, "path": "../"}]},
                         {"material": [1, 0, 0, 0, 2]}, {"source": "tile.obj"}):
                call("asset_export", bad=True, name="invalid",
                     **({"primitive": "cube", **args} if args else {}))
                assert not (root / "invalid").exists()
            material = [.2, .3, .4, .5, .6]
            obj = call("asset_export", name="piece", primitive="cube", material=material,
                       keys=[{"frame": 0}, {"frame": 20, "x": 4, "yaw": 60}])
            assert obj["triangles"] == 12 and obj["material"] == material
            key = call("asset_inspect", source="piece", frame=10)
            assert key["pose"] == [2, 0, 0, 30, 1]
            saved = (root / "piece" / "model.obj").read_bytes()
            call("asset_export", bad=True, name="piece", primitive="sphere")
            assert (root / "piece" / "model.obj").read_bytes() == saved
            for op, count in (("reverse", 12), ("erase", 11), ("extrude", 18),
                              ("subdivide", 15)):
                result = call("asset_export", name=op, source="piece", face=2,
                              operation=op, scale=2, mirror=True, swapYZ=True)
                assert result["triangles"] == count and result["keys"] == obj["keys"]
            assert call("asset_export", name="single", source="tile.obj",
                        center=True)["triangles"] == 1
            if fbx:
                imported = call("asset_inspect", source="tile.fbx")
                assert imported["triangles"] > 0
                result = call("asset_export", source="tile.fbx", name="converted")
                assert result["triangles"] == imported["triangles"]
            if "asset_capture" in tools:
                frames = {call("asset_capture", source=source)
                          for source in ("tile.tga", "voice.wav", "piece")}
                assert len(frames) == 3
            assert (inputs / "tile.obj").read_bytes() == geometry
            assert call("editor_status") == initial
            assert rpc("ping")["result"] == {}
            print("Asset workspace tests passed")
