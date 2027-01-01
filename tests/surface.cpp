#include "../src/document.hpp"
#include "../src/platform.hpp"
#include "../src/surface.hpp"
#include "../src/view.hpp"
#include <cassert>
#include <iostream>
#include <sstream>

int main() {
    constexpr uint32_t ground = 0x988461;
    assert(surface::terrain(ground, .5f, 0) > surface::terrain(ground, -.5f, 0));
    assert(surface::water(ground, 0, 1, 2, 3) == ground);
    assert(surface::water(ground, .1f, 1, 2, 3) != surface::water(ground, 2, 1, 2, 3));
    assert(surface::water(ground, 2, 1, 2, 140) == surface::water(ground, 2, 3, 4, 140));

    View v;
    uint32_t header[] = {0x31444842, 1, 0, 0, 1, 1, 0, 0, 0, 1};
    std::string bytes(reinterpret_cast<char *>(header), sizeof(header));
    bytes.resize(bytes.size() + 6 * 1024 * 1024);
    std::istringstream scene(bytes);
    v.loadStream(scene);
    v.groundMaterial = [](int, int, uint32_t) { return ground; };
    v.top = true;
    v.distance = 10;
    editor::Document d;
    Canvas c{320, 200, std::vector<uint32_t>(320 * 200)};
    auto draw = [&] { v.draw(c, 0, 0, c.w, c.h, d, -1); };
    draw();
    const auto dry = c.pixels;
    assert(dry[100 * c.w + 160] == surface::terrain(ground, 0, 0));
    assert(v.setWater(2));
    draw();
    const auto flooded = c.pixels;
    assert(flooded != dry && v.ground(0, 0) == 2);
    assert(v.brush(0, 0, 4, 5));
    draw();
    assert(c.pixels[100 * c.w + 160] == dry[100 * c.w + 160]);
    assert(c.pixels[100 * c.w + 8] == flooded[100 * c.w + 8]);
    assert(v.undoLand());
    draw();
    assert(c.pixels == flooded);
    assert(v.undoLand());
    draw();
    assert(c.pixels == dry);
    std::cout << "Terrain normals, water depth, shoreline and undo redraw passed\n";
}
