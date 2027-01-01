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
    "Place marker":"map-pin-plus","Import model":"file-box","New model":"box","Navigation":"route","Dialogue":"messages-square","Graphics and weather":"cloud-sun","Cinematics":"film", "Mission debugger":"bug", "Local history":"history",
    "Terrain brush": "brush", "Areas": "scan","Scene tools": "group", "Solo start": "user",
    "2 player starts": "users", "3 player starts": "users-round", "4 player starts": "users-round",
    "Campaign": "map-pinned", "Find command": "search", "Library": "library",
    "Vehicles": "truck", "Buildings": "building-2", "People": "users",
    "Mission markers": "flag", "Split view": "columns-2", "Minimap": "radar",
    "Mission map": "map", "Return to camera": "history", "North up": "compass",
    "Tutorials": "book-open", "Welcome": "house", "Customize...": "palette",
    "Raise": "mountain", "Lower": "shovel", "Water +0.5": "waves",
    "Water -0.5": "waves", "Undo terrain": "undo-2", "Redo terrain": "redo-2",
    "Model viewer": "box", "Sound editor": "audio-lines", "Texture editor": "paintbrush",
    "Benchmark": "chart-no-axes-combined", "Paste at view center": "clipboard-plus",
    "Pop out map": "external-link", "Pop out camera": "camera",
    "Close second window": "panel-right-close", "OpenGL": "monitor",
    "Split horizontally": "rows-2", "Split vertically": "columns-2",
    "Software": "cpu", "Vulkan": "monitor-cog",
    "Increase": "plus", "Decrease": "minus", "Checked": "check",
    "Dual cameras": "panels-top-left", "Swap cameras": "arrow-left-right", "Reverse panes": "flip-horizontal-2",
    "Customize layout": "panels-left-bottom", "Reset layout": "panels-top-left", "Swap Grid and Show": "arrow-up-down",
    "Play in viewport": "monitor-play", "Play fullscreen": "maximize",
    "Pause": "pause", "Step": "step-forward", "Stop": "square",
    "Restart": "rotate-ccw", "Fullscreen": "maximize",
    "Drop down": "chevron-down",
    "Pop out tools": "panel-left-open", "Mod manager": "package",
    "General information": "file-pen-line", "Validate mission": "list-checks",
    "Toggle side panel": "panel-left", "Move tools to other side": "columns-2",
    "Move minimap": "move", "Customize toolbar": "settings-2", "Single view": "square",
    **{f"Save position {n}": "bookmark-plus" for n in range(1, 4)},
    **{f"Recall position {n}": "bookmark" for n in range(1, 4)},
    "Map editor": "map-pinned", "Heatmaps": "chart-no-axes-combined",
    "Waypoints": "waypoints", "Route lines": "route",
    "Animation editor": "clapperboard", "New texture": "image-plus",
    "Command palette": "square-terminal", "Dock all windows": "panels-top-left",
    "Face": "triangle", "Part": "component", "Cube": "box", "Plane": "square-dashed",
    "Cylinder": "cylinder", "Sphere": "globe", "Extrude": "bring-to-front",
    "Subdivide": "grid-2x2", "Reverse": "flip-vertical", "Mirror X": "flip-horizontal",
    "Recenter": "focus", "Set key": "diamond-plus", "Remove key": "diamond-minus",
    "Prev": "step-back", "Next": "step-forward", "Play": "play",
    "Copy CSV": "clipboard-copy", "Slowest": "timer", "Set baseline": "flag",
    "Resume": "play", "Run again": "rotate-ccw", "Editor orbit": "orbit",
    "Mission run": "monitor-play", "Normals": "axis-3d", "UV checker": "grid-2x2",
    "Unlit": "sun", "Reset view": "rotate-ccw", "Isolate": "scan",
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
