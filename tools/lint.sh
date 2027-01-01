#!/bin/sh
set -eu
cd "$(dirname "$0")/.."
clang-tidy src/history.cpp src/versions.cpp src/metrics.cpp src/live.cpp src/document.cpp \
  -checks='-*,clang-analyzer-*,bugprone-use-after-move,bugprone-dangling-handle,performance-unnecessary-copy-initialization' \
  -warnings-as-errors='*' -- -std=c++17 $(pkg-config --cflags sdl3)
