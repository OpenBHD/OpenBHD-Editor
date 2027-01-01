#!/bin/sh
# Install a verified SDL development kit into a new, user-selected directory.
set -eu
dest=${1:?Usage: sh tools/fetch_sdl_mingw.sh NEW_DIRECTORY}
if [ -e "$dest" ] || [ -L "$dest" ]; then
    echo "Refusing to replace $dest" >&2
    exit 2
fi
version=3.4.22
sha=ae41d22d9ce52214e9d691415caaa1205d9e3eedd0a903a87b0202dba73975c0
mkdir -p "$(dirname "$dest")"
tmp=$(mktemp -d "$dest.tmp.XXXXXXXX")
trap 'rm -rf -- "$tmp"' EXIT
curl --proto '=https' -fsSL --retry 3 "https://github.com/libsdl-org/SDL/releases/download/release-$version/SDL3-devel-$version-mingw.tar.gz" -o "$tmp/sdk.tar.gz"
(cd "$tmp" && echo "$sha  sdk.tar.gz" | sha256sum -c -)
tar -xzf "$tmp/sdk.tar.gz" -C "$tmp" "SDL3-$version/x86_64-w64-mingw32" "SDL3-$version/LICENSE.txt"
mv "$tmp/SDL3-$version" "$dest"
