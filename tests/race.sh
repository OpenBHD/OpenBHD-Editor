#!/bin/sh
# Use a private SDL event queue and a temporary history. No game files needed.
set -eu
cd "$(dirname "$0")/.."
tmp=$(mktemp -d)
trap 'rm -rf -- "$tmp"' EXIT
export TMPDIR="$tmp" SDL_AUDIO_DRIVER=dummy SDL_VIDEO_DRIVER=dummy
# These tests need neither desktop services nor the user's session bus.
export DBUS_SESSION_BUS_ADDRESS=disabled: DBUS_SYSTEM_BUS_ADDRESS=disabled:
export TSAN_OPTIONS=halt_on_error=1:second_deadlock_stack=1
# shellcheck disable=SC2046
"${CXX:-clang++}" -std=c++17 -g -O1 -fsanitize=thread -fno-omit-frame-pointer \
  -pthread -Wall -Wextra tests/race.cpp src/history.cpp src/live.cpp \
  $(pkg-config --cflags --libs sdl3) -o "$tmp/race"
timeout 45 "$tmp/race"
