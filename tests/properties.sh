#!/bin/sh
set -eu
cd "$(dirname "$0")/.."
tmp=$(mktemp -d)
trap 'rm -rf -- "$tmp"' EXIT
flags="-O2"
if [ "${SANITIZE:-0}" = 1 ]; then
    flags="-O1 -g -fsanitize=address,undefined,float-cast-overflow -fno-sanitize-recover=all -fno-omit-frame-pointer"
fi
# shellcheck disable=SC2046,SC2086
"${CXX:-c++}" -std=c++17 -Wall -Wextra $flags tests/properties.cpp src/navigation.cpp \
    src/navigation_geometry.cpp src/document.cpp src/view.cpp $(pkg-config --cflags --libs sdl3) -o "$tmp/check"
"$tmp/check" "$tmp" "$@"
