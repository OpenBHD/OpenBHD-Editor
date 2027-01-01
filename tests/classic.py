"""Test staging without game files."""
from pathlib import Path
import struct
import subprocess
import sys
import tempfile

TOOL = Path(__file__).resolve().parents[1] / "tools" / "classic.py"


def run(name="nightops", fail=False, mod=False):
    result = subprocess.run([sys.executable, str(TOOL), str(mission), str(output),
                             "--name", name, *(["--mod"] if mod else [])], capture_output=True, text=True, timeout=10)
    assert result.returncode == (2 if fail else 0), result.stderr


with tempfile.TemporaryDirectory() as root:
    folder = Path(root)
    mission = folder / "Draft.BMS"
    output = folder / "stage"
    data = b"BMS\x11" + bytes(616 + 20096 + 16 - 4)
    mission.write_bytes(data)
    (folder / "Draft.land").write_bytes(b"Editor only")
    (folder / "other.wac").write_bytes(b"Unrelated")
    for bad in ("../a", "COM1", "spbhd_01", "BH01", "twelveletters", " ", "aa.bms"):
        run(bad, fail=True)
        assert not output.exists()
    run()
    assert list(output.iterdir()) == [output / "nightops.bms"]
    assert (output / "nightops.bms").read_bytes() == data
    run("other", fail=True)
    assert len(list(output.iterdir())) == 1
    output = folder / "full"
    script = folder / "DRAFT.wAc"
    graph = folder / "draft.AIN"
    script.write_bytes(b"// caf\xe9\r\n")
    graph.write_bytes(struct.pack("<4sII", b"NAI2", 0, 256) + bytes(3072))
    run("Harbor")
    assert len(list(output.iterdir())) == 3
    for src in (mission, script, graph):
        assert (output / ("harbor" + src.suffix.lower())).read_bytes() == src.read_bytes()
    output = folder / "Night Patrol"
    run("Harbor", mod=True)
    run("Harbor", mod=True, fail=True)
    assert list(output.iterdir()) == [output / "Files"]
    assert len(list((output / "Files").iterdir())) == 3
    for src in (mission, script, graph):
        assert (output / "Files" / ("harbor" + src.suffix.lower())).read_bytes() == src.read_bytes()
    output = folder / "invalid"
    for src, bogus in ((mission, data[:-1]), (graph, b"NAI2"), (script, b"hello\0")):
        previous = src.read_bytes()
        src.write_bytes(bogus)
        run(fail=True)
        assert not output.exists()
        src.write_bytes(previous)
    if sys.platform != "win32":
        script.unlink()
        script.symlink_to(folder / "other.wac")
        run(fail=True)
        assert not output.exists()
        script.unlink()
    (folder / "dfbhd.exe").touch()
    run(fail=True)
    assert not output.exists()
print("Classic staging checks passed")
