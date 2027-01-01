#include "../src/paint.hpp"
#include "../src/interface.hpp"
#include "../src/land.hpp"
#include <cassert>
#include <iostream>
#include <sstream>
#ifdef OPENBHD_ENGINE
#include "terrain_edits.hpp"
#endif
static void flat(View &v) {
    uint32_t header[] = {0x31444842, 1, 0, 0, 1, 1, 0, 0, 0, 1};
    std::string raw(reinterpret_cast<char *>(header), sizeof(header));
    raw.resize(raw.size() + 6 * 1024 * 1024);
    std::istringstream stream(raw);
    v.loadStream(stream);
}
int main(int argc, char **argv) {
    assert(argc == 2);
    auto folder = std::filesystem::path(argv[1]);
    auto file = folder / "paint.bms";
    View v;
    flat(v);
    Paint tool;
    tool.open(v);
    auto original = v.groundColor(-4, 8);
    tool.strength = 1;
    tool.color = 0x334455;
    assert(tool.dab(v, -4, 8) && v.groundColor(-4, 8) == tool.color);
    assert(v.groundColor(508, 8) == original);
    assert(v.undoLand() && v.groundColor(-4, 8) == original);
    assert(v.redoLand() && v.groundColor(-4, 8) == tool.color);
    tool.mode = Paint::Texture;
    bool rejected = false;
    try {
        tool.dab(v, -4, 8);
    } catch (const std::runtime_error &) {
        rejected = true;
    }
    assert(rejected);
    tool.layer = 2;
    tool.preset(v, 2);
    assert(tool.dab(v, -4, 8));
    auto grass = v.groundColor(-4, 8);
    assert(grass != tool.color);
    tool.layer = 0;
    tool.preset(v, 0);
    assert(tool.dab(v, -4, 8));
    assert(v.groundColor(-4, 8) == grass);
    tool.layer = 2;
    tool.tile(v, 0, {});
    assert(v.groundColor(-4, 8) != grass);
    assert(v.undoLand() && v.groundColor(-4, 8) == grass);
    tool.layer = 1;
    tool.preset(v, 1);
    tool.tile(v, 12, {});
    v.saveLand(file);
    View copy;
    flat(copy);
    copy.loadLand(file);
    assert(copy.groundColor(-4, 8) == grass);
    assert(copy.groundColor(-4, 8, false) == tool.color);
#ifdef OPENBHD_ENGINE
    auto path = folder / "paint.land";
    std::ifstream input(path, std::ios::binary);
    bhd::Bytes bytes(std::filesystem::file_size(path));
    input.read(reinterpret_cast<char *>(bytes.data()), bytes.size());
    bhd::TerrainEdits patch;
    patch.load(bytes);
    assert(patch.tiles[1].repeat == 12 && patch.at(-4, 8)->layers == 0xff00ff);
#endif
    tool.mode = Paint::Restore;
    assert(tool.dab(v, -4, 8));
    assert(v.groundColor(-4, 8) == original);
    tool.mode = Paint::Flatten;
    tool.height = 7;
    assert(tool.dab(v, 2, -2));
    assert(v.ground(2, -2) == 7);
    tool.mode = Paint::Raise;
    tool.radius = 1;
    assert(tool.dab(v, 2, -2));
    assert(v.ground(2, -2) == 8);
    tool.mode = Paint::Smooth;
    assert(tool.dab(v, 2, -2));
    assert(v.ground(2, -2) < 8);
    Canvas c{960, 640, std::vector<uint32_t>(960 * 640)};
    string notice;
    tool.mode = Paint::Raise;
    tool.draw(c, colors[4], v);
    SDL_Event e{};
    e.type = SDL_EVENT_MOUSE_BUTTON_DOWN;
    e.button.button = SDL_BUTTON_LEFT;
    e.button.x = 330;
    e.button.y = 200;
    auto press = [&] { assert(tool.event(e, v, 260, 66, 960, 640, notice)); };
    double base = v.ground(0, 0);
    press();
    e.type = SDL_EVENT_MOUSE_BUTTON_UP;
    press();
    assert(v.ground(0, 0) == base + 1);
#if SDL_VERSION_ATLEAST(3, 4, 0)
    if (SDL_getenv("SDL_VIDEO_DRIVER") && string(SDL_getenv("SDL_VIDEO_DRIVER")) == "dummy") {
        assert(SDL_Init(SDL_INIT_VIDEO));
        Land::Bytes png(4096);
        auto source = SDL_CreateSurface(16, 16, SDL_PIXELFORMAT_RGB24);
        assert(source &&
               SDL_FillSurfaceRect(source, nullptr, SDL_MapSurfaceRGB(source, 90, 70, 50)));
        auto io = SDL_IOFromMem(png.data(), png.size());
        assert(io && SDL_SavePNG_IO(source, io, false));
        png.resize(SDL_TellIO(io));
        SDL_CloseIO(io);
        SDL_DestroySurface(source);
        auto callback = [](void *p, const char *, size_t *n) -> const void * {
            auto &bytes = *static_cast<Land::Bytes *>(p);
            *n = bytes.size();
            return bytes.data();
        };
        const char *mime = "image/png";
        assert(SDL_SetClipboardData(callback, nullptr, &png, &mime, 1));
        tool.mode = Paint::Texture;
        tool.layer = 2;
        tool.draw(c, colors[4], v);
        e.type = SDL_EVENT_MOUSE_BUTTON_DOWN;
        e.button.x = 760;
        e.button.y = 550;
        press();
        assert(tool.dab(v, 5, 5));
        assert(v.groundColor(5, 5) == 0x5a4632);
        SDL_Quit();
    }
#endif
    auto click = [&](int x, int y) {
        tool.draw(c, colors[0], v);
        e = {};
        e.type = SDL_EVENT_MOUSE_BUTTON_DOWN;
        e.button.button = SDL_BUTTON_LEFT;
        e.button.x = 656 + x;
        e.button.y = 96 + y;
        press();
    };
    int radius = tool.radius;
    click(262, 138);
    assert(tool.radius == radius + 1);
    click(140, 138);
    click(140, 168);
    click(260, 195);
    click(120, 224);
    assert(tool.square);
    click(44, 225);
    assert(!tool.square);
    click(31, 77);
    assert(tool.mode == Paint::Flatten);
    click(265, 265);
    click(265, 335);
    click(30, 370);
    click(202, 227);
    click(251, 228);
    click(114, 77);
    assert(tool.mode == Paint::Color);
    click(60, 302);
    click(265, 334);
    click(10, 365);
    click(37, 425);
    assert((tool.color & 0xff00) == 0);
    click(222, 76);
    assert(tool.mode == Paint::Texture);
    click(129, 263);
    assert(tool.layer == 1);
    click(259, 335);
    click(121, 370);
    click(40, 423);
    assert(tool.dab(v, 8, 8));
    click(121, 424);
    click(210, 424);
    bool removed = false;
    try {
        tool.dab(v, 12, 12);
    } catch (const std::runtime_error &) {
        removed = true;
    }
    assert(removed);
    for (auto key : {SDLK_LEFTBRACKET, SDLK_RIGHTBRACKET, SDLK_Z, SDLK_Y}) {
        e = {};
        e.type = SDL_EVENT_KEY_DOWN;
        e.key.key = key;
        e.key.mod = SDL_KMOD_CTRL;
        press();
    }
    click(33, 51);
    e.button.x = 330;
    e.button.y = 200;
    press();
    e.type = SDL_EVENT_MOUSE_MOTION;
    e.motion.x = 440;
    e.motion.y = 245;
    press();
    e.type = SDL_EVENT_MOUSE_BUTTON_UP;
    e.button.button = SDL_BUTTON_LEFT;
    press();
    Land land;
    uint64_t stroke = 0;
    for (int i = 1; i < 70; i++) {
        Land::Stroke s;
        s.changes.push_back({42, {i - 1}, {i}, i > 1});
        land.apply(std::move(s), &stroke);
    }
    assert(land.history.size() == 1 && land.history[0].changes.size() == 1);
    land.replay(land.history[0], false);
    assert(land.cells.empty());
    land.replay(land.history[0], true);
    assert(land.cells.at(42).height == 69);
    std::cout << "Terrain colors, material slots, stroke undo and save passed\n";
}
