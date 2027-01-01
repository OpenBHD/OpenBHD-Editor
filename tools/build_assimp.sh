#!/bin/sh
# Build only the readers used by the native model workspace.
set -eu
dest=${1:?Usage: sh tools/build_assimp.sh INSTALL_PREFIX [windows]}
mkdir -p "$dest"
dest=$(cd "$dest" && pwd)
build=$(mktemp -d)
trap 'rm -rf -- "$build"' EXIT
cd "$build"
version=6.0.6
hash=5f7ed412b76575621df0525a762b31da5874afff352b3a890c6308db4ac7204c
curl -fsSL --proto '=https' --proto-redir '=https' --retry 3 \
  "https://codeload.github.com/assimp/assimp/tar.gz/refs/tags/v$version" -o source.tgz
echo "$hash  source.tgz" | sha256sum -c -
tar -xzf source.tgz
src=assimp-$version
case "${2:-native}" in
  native) set -- ;;
  windows)
    set -- -DCMAKE_SYSTEM_NAME=Windows -DCMAKE_C_COMPILER="${CC:-x86_64-w64-mingw32-gcc}" \
      -DCMAKE_CXX_COMPILER="${CXX:-x86_64-w64-mingw32-g++}" \
      -DCMAKE_RC_COMPILER=x86_64-w64-mingw32-windres ;;
  *) echo 'Expected native or windows' >&2; exit 2 ;;
esac
cmake -S "$src" -B build -G Ninja -DCMAKE_BUILD_TYPE=Release \
  -DCMAKE_INSTALL_PREFIX="$dest" -DCMAKE_INSTALL_LIBDIR=lib \
  -DCMAKE_POSITION_INDEPENDENT_CODE=ON -DBUILD_SHARED_LIBS=OFF \
  -DASSIMP_BUILD_ZLIB=ON -DASSIMP_BUILD_TESTS=OFF -DASSIMP_BUILD_ASSIMP_TOOLS=OFF \
  -DASSIMP_NO_EXPORT=ON -DASSIMP_WARNINGS_AS_ERRORS=OFF \
  -DASSIMP_BUILD_ALL_IMPORTERS_BY_DEFAULT=OFF -DASSIMP_BUILD_FBX_IMPORTER=ON \
  -DASSIMP_BUILD_GLTF_IMPORTER=ON -DASSIMP_BUILD_COLLADA_IMPORTER=ON \
  -DASSIMP_BUILD_PLY_IMPORTER=ON -DASSIMP_BUILD_STL_IMPORTER=ON \
  -DASSIMP_BUILD_3DS_IMPORTER=ON "$@"
cmake --build build --parallel "${CMAKE_BUILD_PARALLEL_LEVEL:-3}"
cmake --install build
cp "$src/LICENSE" "$dest/LICENSE-assimp.txt"
for lib in zlib poly2tri earcut-hpp; do
  cp "$src/contrib/$lib/LICENSE" "$dest/LICENSE-$lib.txt"
done
cp "$src/contrib/pugixml/LICENSE.md" "$dest/LICENSE-pugixml.md"
cp "$src/contrib/rapidjson/license.txt" "$dest/LICENSE-rapidjson.txt"
