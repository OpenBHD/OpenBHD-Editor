#!/bin/sh
set -eu
cd "$(dirname "$0")/.."
tmp=$(mktemp -d)
trap 'rm -rf -- "$tmp"' EXIT
for stage in vert frag; do
    glslangValidator -V "src/gpu.$stage" -o "$tmp/gpu.$stage.spv"
done
cp src/glscene.vert src/gpu.frag "$tmp/"
export SDL_VIDEO_DRIVER=offscreen
unset OPENBHD_GPU OPENBHD_GL
cxx=${CXX:-g++}
for api in GPU GL; do
    "$cxx" -std=c++17 -O2 "-DOPENBHD_$api" tests/gpu.cpp src/gpu.cpp src/glscene.cpp $(pkg-config --cflags --libs sdl3) -o "$tmp/test-$api"
    "$tmp/test-$api"
done
compile_render() {
    "$cxx" -std=c++17 -O2 -DOPENBHD_GPU -DOPENBHD_GL tests/render.cpp src/view.cpp src/document.cpp src/campaign.cpp src/gpu.cpp src/glscene.cpp "$@" $(pkg-config --cflags --libs sdl3) -o "$tmp/render"
}
if [ "$#" -gt 0 ]; then
    native=${OPENBHD_ENGINE:?Set OPENBHD_ENGINE for campaign tests}/native
    compile_render -DOPENBHD_ENGINE -I"$native" "$native/runtime.cpp" "$native/world.cpp"
    if [ "$#" -eq 1 ]; then
        set -- "$1" BH00 BH01 BH02 BH03 BH04 BH06 BH08 BH10 BH11 BH13 BH14 BH15 BH16 BH17 BH18 BH19 BH20 TS01 TS02 TS03 TS04 TS05 TS06 TS07 TS08 TS09 TS10 TS11
    fi
else
    compile_render
fi
"$tmp/render" "$@"
# Force actual startup failures beside the executable, from an unrelated cwd.
(
    cd /
    "$tmp/render" --startup "$tmp" Vulkan
    echo Software > "$tmp/renderer.txt"
    "$tmp/render" --startup "$tmp" Software
    OPENBHD_GL=1 "$tmp/render" --startup "$tmp" OpenGL
    echo OpenGL > "$tmp/renderer.txt"
    "$tmp/render" --startup "$tmp" OpenGL
    echo corrupt > "$tmp/renderer.txt"
    "$tmp/render" --startup "$tmp" Vulkan
    echo "Auto renderer" > "$tmp/renderer.txt"
    mv "$tmp/gpu.vert.spv" "$tmp/missing.spv"
    "$tmp/render" --startup "$tmp" OpenGL
    mv "$tmp/glscene.vert" "$tmp/missing.vert"
    "$tmp/render" --startup "$tmp" Software
)
