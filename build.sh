#!/bin/sh
set -eu
cd "$(dirname "$0")"
cxx=${CXX:-g++}
out=${OUT:-dist}
mkdir -p "$out"
case "$("$cxx" -dumpmachine)" in
    *mingw*)
        sdk=${SDL3_MINGW:?Set SDL3_MINGW to the SDL x86_64-w64-mingw32 directory}
        set -- -I"$sdk/include" "$sdk/lib/libSDL3.dll.a" -lgdi32 -lwinmm -lpsapi -mwindows -static -Wl,--dynamicbase,--high-entropy-va,--nxcompat
        cp "$sdk/bin/SDL3.dll" "$out/"
        sh tools/package-icon.sh "$out"
        windres=${WINDRES:-$("$cxx" -dumpmachine)-windres}
        command -v "$windres" >/dev/null || windres=windres
        "$windres" -i "$out/editor.rc" -o "$out/editor.res.o"
        set -- "$out/editor.res.o" "$@"
        ext=.exe ;;
    *)
        # shellcheck disable=SC2046
        set -- $(pkg-config --cflags --libs 'sdl3 >= 3.2' fontconfig freetype2) -fPIE -pie -fstack-clash-protection -Wl,-z,relro,-z,now,-z,noexecstack
        ext= ;;
esac
if [ "${OPENBHD_REPORTS:-1}" = 0 ]; then
    set -- -DOPENBHD_NO_REPORTS "$@"
elif [ -n "${OPENBHD_SENTRY_DSN:-}" ]; then
    if [ "$ext" = .exe ]; then set -- "$@" -lwinhttp
    else set -- "$@" -lcurl
    fi
    set -- "-DOPENBHD_SENTRY_DSN=\"$OPENBHD_SENTRY_DSN\"" "$@"
fi
if [ -n "${ASSIMP_ROOT:-}" ]; then
    set -- -DOPENBHD_ASSIMP -I"$ASSIMP_ROOT/include" "$@" -L"$ASSIMP_ROOT/lib" -lassimp -lzlibstatic
elif [ -z "$ext" ] && pkg-config --exists assimp; then
    set -- -DOPENBHD_ASSIMP "$@" $(pkg-config --libs --cflags assimp)
fi
if [ "${OPENGL:-1}" = 1 ]; then
    cp src/glscene.vert src/gpu.frag "$out/"
    set -- -DOPENBHD_GL "$@"
fi
# The Vulkan backend is optional. Request it explicitly in release builds.
if [ "${GPU:-auto}" = 1 ] || { [ "${GPU:-auto}" = auto ] && command -v glslangValidator >/dev/null; }; then
    for stage in vert frag; do
        glslangValidator -V "src/gpu.$stage" -o "$out/gpu.$stage.spv"
    done
    set -- -DOPENBHD_GPU "$@"
fi
if [ -n "${OPENBHD_ENGINE:-}" ]; then
    native="$OPENBHD_ENGINE/native"
    if [ -n "${OPENBHD_RENDERER:-}" ] && [ "${GPU:-auto}" != 0 ]; then
        sh "$OPENBHD_RENDERER/tools/native_shaders.sh" "$out"
        renderer="$OPENBHD_RENDERER/src/native"
        set -- -DOPENBHD_PLAY_VULKAN -I"$renderer" -I"$out" "$renderer/geometry.cpp" "$@"
    fi
    set -- -DOPENBHD_ENGINE -I"$native" "$native/runtime.cpp" "$native/world.cpp" \
        "$native/scene.cpp" "$native/events.cpp" "$native/routes.cpp" "$native/wac.cpp" "$native/landscape.cpp" "$@"
fi
if [ -n "${JSON_INCLUDE:-}" ];then
    set -- -DOPENBHD_MCP -I"$JSON_INCLUDE" "$@"
fi
"$cxx" -std=c++17 -pthread -ffp-contract=off -O2 -Wformat=2 -Werror=format-security -Wall -Wextra -fstack-protector-strong -D_FORTIFY_SOURCE=2 src/*.cpp "$@" -o "$out/OpenBHD-Editor$ext"
