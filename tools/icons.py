"""Regenerate Lucide masks with rsvg-convert and Pillow, outside normal builds.

Download https://registry.npmjs.org/lucide-static/-/lucide-static-0.468.0.tgz
then run python3 tools/icons.py PATH_TO_TGZ from the editor checkout.
"""

import hashlib
import io
from pathlib import Path
import subprocess
import sys
import tarfile

from PIL import Image

DIGEST = "d87c47325f0b2ac3ad2d6f056889da32b8f1216eafe4ed6534bc02786effe8cc"
NAMES = {
    "New": "file-plus", "Open": "folder-open", "Save": "save",
    "Save as": "save-all", "Exit": "log-out", "Undo": "undo-2", "Redo": "redo-2",
    "Select": "mouse-pointer", "Move": "move", "Rotate": "rotate-cw",
    "Height": "move-vertical", "Top View": "map", "3D View": "box",
    "Wireframe": "axis-3d", "Focus": "focus", "Grid": "grid-3x3",
    "Snap": "magnet", "Markers": "map-pin", "Ground": "mountain", "Info": "info",
    "Objects": "list-tree", "Copy": "copy", "Paste": "clipboard-paste",
    "Duplicate": "copy-plus", "Delete": "trash-2", "Controls": "keyboard",
    "Find": "search", "Events": "git-branch", "Script": "file-code-2",
    "Validate": "circle-check", "Playtest": "play", "Co-op": "users",
    "Appearance": "palette", "Close": "x", "Restore": "panels-top-left",
    "Minimize": "minus", "Maximize": "square",
}


def icon(archive, action, name):
    source = archive.extractfile(f"package/icons/{name}.svg").read()
    png = subprocess.run(["rsvg-convert", "-w", "16", "-h", "16"],
                         input=source, capture_output=True, check=True).stdout
    with Image.open(io.BytesIO(png)) as image:
        alpha = image.getchannel("A").tobytes()
    mask = "".join(format((value + 8) // 17, "x") for value in alpha)
    if len(mask) != 256 or not any(alpha):
        raise ValueError(name)
    rows = "\n".join('     "' + mask[i:i+64] + '"' for i in range(0, 256, 64))
    return '    {"' + action + '",\n' + rows + '},\n'


def main(path):
    data = path.read_bytes()
    if hashlib.sha256(data).hexdigest() != DIGEST:
        raise ValueError("Expected lucide-static 0.468.0")
    with tarfile.open(fileobj=io.BytesIO(data), mode="r:gz") as archive:
        generated = "".join(icon(archive, k, v) for k, v in NAMES.items())
    target = Path(__file__).resolve().parents[1] / "src/icons.cpp"
    before, tail = target.read_text().split("// BEGIN ICONS\n")
    _, after = tail.split("// END ICONS\n")
    target.write_text(before + "// BEGIN ICONS\n" + generated + "// END ICONS\n" + after)


if __name__ == "__main__":
    main(Path(sys.argv[1]))
