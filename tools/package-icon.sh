#!/bin/sh
# Create the PE icon resource from the same PNG as the native SDL window.
set -eu
out=${1:?Output directory}
mkdir -p "$out"
python3 - "$out" <<'PY'
import pathlib
import struct
import sys

out = pathlib.Path(sys.argv[1]).resolve()
png = bytes.fromhex("".join(pathlib.Path("src/desktop-icon.inc").read_text().split('"')[1::2]))
assert png[:8] == b"\x89PNG\r\n\x1a\n"
assert struct.unpack(">II", png[16:24]) == (128, 128)
(out/"editor.ico").write_bytes(struct.pack("<HHHBBBBHHII", 0, 1, 1, 128, 128, 0, 0, 1, 32,
                                          len(png), 22) + png)
(out/"editor.rc").write_text('1 ICON "' + (out/"editor.ico").as_posix() + '"\n')
PY
