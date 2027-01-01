#!/bin/sh
# Usage: sh tools/package.sh Linux|Windows BUILD_DIRECTORY EMPTY_OUTPUT_DIRECTORY
set -eu
os=${1:?Choose Linux or Windows}
src=$(realpath "${2:?Build directory}")
mkdir -p "${3:?Destination}"
out=$(realpath "$3")
test -z "$(ls -A "$out")" || { echo "Output directory must be empty" >&2; exit 1; }
cd "$(dirname "$0")/.."
tmp=$(mktemp -d "${TMPDIR:-/var/tmp}/openbhd-package.XXXXXXXX")
trap 'rm -rf "$tmp"' EXIT
id=org.openbhd.Editor
app="$tmp/OpenBHD-Editor"
mkdir -p "$app/dist"
cp LICENSE LICENSE-icons.txt LICENSE-json.txt README.md STATUS.md MCP.md CHANGELOG.md TODO.md "$app/"
mkdir -p "$app/docs/releases" "$app/examples"
cp docs/releases/*.md "$app/docs/releases/"
cp examples/*.json "$app/examples/"
mkdir -p "$app/tools"
cp tools/classic.py "$app/tools/"
cp docs/*.md "$app/docs/"
cp docs/*.webp "$app/docs/"
if [ -n "${ASSIMP_ROOT:-}" ]; then
    mkdir -p "$app/third-party/assimp"
    cp "$ASSIMP_ROOT"/LICENSE* "$app/third-party/assimp/"
fi
for shader in gpu.vert.spv gpu.frag.spv gpu.frag glscene.vert; do
    test -s "$src/$shader"
    cp "$src/$shader" "$app/dist/"
done
case "$os" in
    Windows)
        file "$src/OpenBHD-Editor.exe" | grep 'PE32+.*x86-64'
        cp "$src/OpenBHD-Editor.exe" "$src/SDL3.dll" "$app/dist/"
        cp "${SDL3_MINGW:?Set SDL3_MINGW}/../LICENSE.txt" "$app/dist/SDL3-LICENSE.txt"
        cp packaging/editor.nsi "$tmp/"
        sh tools/package-icon.sh "$tmp"
        # Generate exact uninstall entries. Never recursively remove a user directory.
        python3 - "$tmp" <<'PY'
from pathlib import Path
import re
import sys

root = Path(sys.argv[1])
app = root / "OpenBHD-Editor"
install, uninstall = [], []
for f in sorted(app.rglob("*")):
    name = f.relative_to(app).as_posix()
    if f.is_symlink() or not re.fullmatch(r"[a-zA-Z0-9._/-]+", name):
        raise SystemExit("Unexpected package entry")
    win = name.replace("/", "\\")
    if f.is_dir():
        uninstall.append('RMDir "$INSTDIR\\' + win + '"')
    else:
        folder = win.rpartition("\\")[0]
        install += ['SetOutPath "$INSTDIR\\' + folder + '"', 'File "OpenBHD-Editor\\' + win + '"']
        uninstall.append('Delete "$INSTDIR\\' + win + '"')
(root/"install.nsh").write_text("\n".join(install)+"\n")
(root/"uninstall.nsh").write_text("\n".join(reversed(uninstall))+"\n")
PY
        (cd "$tmp" && makensis -V2 editor.nsi)
        mv "$tmp/OpenBHD-Editor-Setup-x64.exe" "$out/"
        ;;
    Linux)
        file "$src/OpenBHD-Editor" | grep 'ELF 64-bit.*x86-64'
        install -m755 "$src/OpenBHD-Editor" "$app/dist/"
        desktop-file-validate "packaging/$id.desktop"
        tree="$tmp/flatpak"
        bundle="$tree/files"
        mkdir -p "$bundle/bin" "$bundle/share/doc/$id" "$bundle/share/applications" \
            "$bundle/share/icons/hicolor/scalable/apps"
        cp packaging/metadata "$tree/"
        cp "packaging/$id.desktop" "$bundle/share/applications/"
        cp "packaging/$id.svg" "$bundle/share/icons/hicolor/scalable/apps/"
        cp "$app"/dist/* "$bundle/bin/"
        cp -r "$app"/tools "$app"/examples "$app"/docs "$app"/LICENSE* "$app"/*.md "$bundle/share/doc/$id/"
        if test -d "$app/third-party"; then cp -r "$app/third-party" "$bundle/share/doc/$id/"; fi
        image="$tmp/AppDir"
        mkdir "$image"
        cp -r "$bundle" "$image/usr"
        mkdir -p "$image/usr/lib"
        cp -L "$(pkg-config --variable=libdir sdl3)/libSDL3.so.0" "$image/usr/lib/"
        license=/usr/share/doc/libsdl3-0/copyright
        if [ ! -s "$license" ]; then license=/usr/share/licenses/SDL3/LICENSE.txt; fi
        cp "$license" "$image/usr/share/doc/$id/SDL3-LICENSE.txt"
        cp "packaging/$id.desktop" "packaging/$id.svg" "$image/"
        install -m755 packaging/AppRun "$image/"
        runtime="$tmp/runtime"
        if [ -n "${OPENBHD_RUNTIME:-}" ]; then
            cp "$OPENBHD_RUNTIME" "$runtime"
        else
            curl --proto '=https' --proto-redir '=https' --retry 3 -fsSL \
                https://github.com/AppImage/type2-runtime/releases/download/20251108/runtime-x86_64 -o "$runtime"
        fi
        echo "2fca8b443c92510f1483a883f60061ad09b46b978b2631c807cd873a47ec260d  $runtime" | sha256sum -c -
        mksquashfs "$image" "$tmp/payload" -comp zstd -all-root -noappend -no-xattrs -no-progress -quiet
        dest="$out/OpenBHD-Editor-x86_64.AppImage"
        cat "$runtime" "$tmp/payload" > "$dest"
        chmod 755 "$dest"
        # Deliberately invalid MCP launch must stop before opening the desktop.
        status=0
        TMPDIR="$tmp" "$dest" --appimage-extract-and-run --mcp 2>"$tmp/smoke" || status=$?
        test "$status" -eq 2 && grep -q 'Usage: OpenBHD-Editor --mcp' "$tmp/smoke" || { cat "$tmp/smoke"; exit 1; }
        flatpak build-finish --command=OpenBHD-Editor --share=ipc --socket=wayland \
            --socket=fallback-x11 --socket=pulseaudio --device=dri --talk-name=org.kde.StatusNotifierWatcher "$tree"
        flatpak build-export "$tmp/repo" "$tree" stable
        flatpak build-bundle "$tmp/repo" "$out/$id.flatpak" "$id" stable
        ostree --repo="$tmp/check" init --mode=archive-z2
        flatpak build-import-bundle "$tmp/check" "$out/$id.flatpak"
        ;;
    *) echo 'Choose Linux or Windows' >&2;exit 2 ;;
esac
(cd "$tmp" && zip -Xqr "$out/OpenBHD-Editor-$os-x64.zip" OpenBHD-Editor)
unzip -tq "$out/OpenBHD-Editor-$os-x64.zip"
