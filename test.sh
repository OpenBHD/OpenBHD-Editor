#!/bin/sh
set -eu
cd "$(dirname "$0")"
tmp=$(mktemp -d)
trap 'rm -rf -- "$tmp"' EXIT
cxx=${CXX:-g++}
"$cxx" -std=c++17 -Wall -Wextra tests/document.cpp src/document.cpp -o "$tmp/document"
"$tmp/document"
"$cxx" -std=c++17 -Wall -Wextra tests/platform.cpp src/platform.cpp src/fonts.cpp $(pkg-config --libs --cflags sdl3 freetype2 fontconfig) -o "$tmp/window"
SDL_VIDEO_DRIVER=dummy "$tmp/window"
"$cxx" -std=c++17 -Wall -Wextra tests/view.cpp src/view.cpp src/campaign.cpp src/document.cpp $(pkg-config --cflags sdl3) -o "$tmp/view"
"$tmp/view"
"$cxx" -std=c++17 -Wall -Wextra tests/script.cpp src/script.cpp src/fonts.cpp $(pkg-config --libs --cflags sdl3 freetype2 fontconfig) -o "$tmp/script"
SDL_VIDEO_DRIVER=dummy "$tmp/script"
"$cxx" -std=c++17 -Wall -Wextra tests/appearance.cpp src/appearance.cpp src/fonts.cpp $(pkg-config --libs --cflags sdl3 freetype2 fontconfig) -o "$tmp/appearance"
SDL_VIDEO_DRIVER=dummy "$tmp/appearance" "$tmp"
"$cxx" -std=c++17 -Wall -Wextra tests/land.cpp src/view.cpp $(pkg-config --cflags sdl3) -o "$tmp/land"
"$tmp/land" "$tmp"
"$cxx" -std=c++17 -Wall -Wextra tests/events.cpp src/events.cpp src/document.cpp src/fonts.cpp $(pkg-config --libs --cflags sdl3 freetype2 fontconfig) -o "$tmp/events"
SDL_VIDEO_DRIVER=dummy "$tmp/events"
"$cxx" -std=c++17 -O2 -Wall -Wextra tests/profile.cpp src/profile.cpp src/view.cpp src/document.cpp src/fonts.cpp $(pkg-config --libs --cflags sdl3 freetype2 fontconfig) -o "$tmp/profile"
SDL_VIDEO_DRIVER=dummy "$tmp/profile"
"$cxx" -std=c++17 -Wall -Wextra tests/camera.cpp $(pkg-config --cflags sdl3) -o "$tmp/camera"
"$tmp/camera"
"$cxx" -std=c++17 -Wall -Wextra tests/model.cpp src/model.cpp src/document.cpp src/view.cpp src/fonts.cpp $(pkg-config --libs --cflags sdl3 freetype2 fontconfig) -o "$tmp/model"
SDL_VIDEO_DRIVER=dummy "$tmp/model"
for module in audio texture;do
  "$cxx" -std=c++17 -Wall -Wextra "tests/$module.cpp" "src/$module.cpp" src/fonts.cpp $(pkg-config --libs --cflags sdl3 freetype2 fontconfig) -o "$tmp/$module"
  SDL_AUDIO_DRIVER=dummy SDL_VIDEO_DRIVER=dummy "$tmp/$module" "$tmp"
done
for module in learn bindings;do
  "$cxx" -std=c++17 -Wall -Wextra "tests/$module.cpp" "src/$module.cpp" src/icons.cpp src/fonts.cpp $(pkg-config --libs --cflags sdl3 freetype2 fontconfig) -o "$tmp/$module"
  SDL_VIDEO_DRIVER=dummy "$tmp/$module" "$tmp"
done
"$cxx" -std=c++17 -Wall -Wextra tests/surface.cpp src/view.cpp $(pkg-config --cflags sdl3) -o "$tmp/surface"
"$tmp/surface"
"$cxx" -std=c++17 -Wall -Wextra tests/auxiliary.cpp src/platform.cpp $(pkg-config --cflags --libs sdl3) -o "$tmp/auxiliary"
SDL_VIDEO_DRIVER=dummy timeout 15 "$tmp/auxiliary"
