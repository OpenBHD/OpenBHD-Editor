#!/bin/sh
set -eu
dir=${1:?Specify an external dependency directory}
mkdir -p "$dir/nlohmann"
tmp=$(mktemp "$dir/nlohmann/json.XXXXXXXX")
trap 'rm -f "$tmp"' EXIT
curl -fsSL --proto '=https' --proto-redir '=https' --retry 3 https://raw.githubusercontent.com/nlohmann/json/v3.12.0/single_include/nlohmann/json.hpp -o "$tmp"
echo "aaf127c04cb31c406e5b04a63f1ae89369fccde6d8fa7cdda1ed4f32dfc5de63  $tmp" | sha256sum -c -
mv "$tmp" "$dir/nlohmann/json.hpp"
