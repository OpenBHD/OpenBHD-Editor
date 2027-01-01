#include "../src/view.hpp"
#include <cassert>
#include <fstream>
#include <iostream>
#include <sstream>
#ifdef OPENBHD_ENGINE
#include "terrain_edits.hpp"
#endif

// Flat terrain repeated every 512 metres. Edits must affect only one copy.
static void flat(View &v) {
    uint32_t header[] = {0x31444842, 1, 0, 0, 1, 1, 0, 0, 0, 1};
    std::string raw(reinterpret_cast<char *>(header), sizeof(header));
    raw.resize(raw.size() + 6 * 1024 * 1024);
    std::istringstream stream(raw);
    v.loadStream(stream);
}
int main(int argc, char **argv) {
    if (argc != 2)
        return 2;
    auto directory = std::filesystem::path(argv[1]);
    auto file = directory / "brush.bms", sidecar = directory / "brush.land";
    if (std::filesystem::exists(sidecar))
        return 2;
    View v;
    flat(v);
    v.loadLand(file);
    assert(!v.landDirty());
    assert(v.brush(-4, 9, 4, 3));
    assert(v.ground(-4, 9) == 3 && v.ground(508, 9) == 0);
    assert(v.landDirty() && v.undoLand() && !v.landDirty());
    assert(v.redoLand());
    assert(v.setWater(.5));
    v.saveLand(file);
    assert(!v.landDirty() && v.undoLand() && v.landDirty());
    View loaded;
    flat(loaded);
    loaded.loadLand(file);
    assert(loaded.water == .5 && loaded.ground(-4, 9) == 3);
    assert(loaded.brush(-4, 9, 2, -1) && loaded.ground(-4, 9) == 2);
#ifdef OPENBHD_ENGINE
    std::ifstream input(sidecar, std::ios::binary);
    bhd::Bytes bytes(std::filesystem::file_size(sidecar));
    input.read(reinterpret_cast<char *>(bytes.data()), bytes.size());
    bhd::TerrainEdits patch;
    patch.load(bytes);
    assert(patch.water == 128 && patch.at(-4, 9)->height == 768 && !patch.at(508, 9));
#endif
    std::cout << "Terrain brush, water and save round trip passed\n";
}
