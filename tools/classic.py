"""Stage a private Instant Action test copy of an editor mission."""
import argparse
from pathlib import Path
import re
import stat
import struct

LIMITS = {".bms": 64 << 20, ".wac": 1 << 20, ".ain": 8 + 52 * 32767 + 3076}


def check(condition, message):
    if not condition:
        raise ValueError(message)


def validate(ext, data):
    """Check file boundaries before copying. The editor handles semantic checks."""
    if ext == ".wac":
        check(b"\0" not in data, "NUL byte in WAC text")
    elif ext == ".ain":
        check(len(data) >= 3084 and data[:4] == b"NAI2", "Expected NAI2 navigation")
        size = 8 + 52 * struct.unpack_from("<I", data, 4)[0]
        check(len(data) == size + 3076 and data[size:size + 4] == struct.pack("<I", 256),
              "Invalid AIN length or zone table")
    else:
        check(len(data) >= 616 and data[:4] == b"BMS\x11", "Expected a BMS v17 mission")
        # Mirror the v17 table boundaries used by Document::decode.
        objects = sum(struct.unpack_from("<4I", data, 164))
        areas, first, second = struct.unpack_from("<HH2xH", data, 576)
        events = 616 + first + second + 176 * objects + 20096 + 32 * areas
        check(events + 12 <= len(data), "Truncated BMS object table")
        count, triggers, actions = struct.unpack_from("<III", data, events)
        tail = events + 12 + 24 * count + 32 * (triggers + actions)
        check(count == struct.unpack_from("<I", data, 180)[0] and tail + 4 <= len(data)
              and tail + 4 + 36 * struct.unpack_from("<I", data, tail)[0] == len(data),
              "Invalid BMS event table")


def stage(mission, output, name, mod=False):
    check(re.fullmatch(r"[A-Za-z][A-Za-z0-9_]{0,7}", name)
          and not re.fullmatch(r"con|prn|aux|nul|(?:com|lpt)\d|(?:bh|ts)\d\d|(?:sp|ts)bhd_\d\d",
                               name.lower()), "Choose a new short mission name, for example nightops")
    check(mission.suffix.lower() == ".bms", "Select a saved .bms file")
    parent = output.parent.resolve(strict=True)
    check(parent.is_dir() and output.name not in ("", ".", ".."), "Choose a new staging folder")
    for folder in (parent, *parent.parents):
        check(not any((folder / marker).exists() for marker in
                      ("dfbhd.exe", "DFBHD.EXE", "resource.pff", "RESOURCE.PFF")),
              "Stage outside the game installation")
    files = {}
    for path in mission.parent.iterdir():
        ext = path.suffix.lower()
        if path.stem.casefold() != mission.stem.casefold() or ext not in LIMITS:
            continue
        check(ext not in files, f"Ambiguous {ext} filenames")
        info = path.lstat()
        check(stat.S_ISREG(info.st_mode) and info.st_size <= LIMITS[ext],
              f"Expected a regular, size-limited {ext} file")
        with path.open("rb") as stream:
            data = stream.read(info.st_size + 1)
        check(len(data) == info.st_size, f"Source changed during read: {path.name}")
        validate(ext, data)
        files[ext] = data
    check(".bms" in files, "Mission file not found")
    target = parent / output.name
    target.mkdir(mode=0o700)
    destination = target / 'Files' if mod else target
    created = []
    try:
        if mod:
            destination.mkdir(mode=0o700)
        for ext, data in sorted(files.items()):
            path = destination / (name.lower() + ext)
            with path.open("xb") as stream:
                created.append(path)
                stream.write(data)
    except BaseException:
        for path in created:
            path.unlink()
        if mod and destination.is_dir():
            destination.rmdir()
        target.rmdir()
        raise
    return created


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("mission", type=Path, help="Saved BMS mission copy")
    parser.add_argument("output", type=Path, help="New folder outside the game")
    parser.add_argument("--name", required=True, help="New loose file stem, up to eight characters")
    parser.add_argument("--mod", action="store_true",
                        help="Group the data under Files for OpenBHD Launcher")
    args = parser.parse_args()
    try:
        files = stage(args.mission, args.output, args.name, args.mod)
    except (ValueError, OSError) as error:
        parser.error(str(error))
    for path in files:
        print(path)
    print("Private test files only. Game archives were left untouched.")


if __name__ == "__main__":
    main()
