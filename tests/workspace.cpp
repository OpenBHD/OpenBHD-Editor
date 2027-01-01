#include <fstream>
#include "../src/auxiliary.hpp"
#include "../src/interface.hpp"
#include "../src/mod_project.hpp"
#include <cassert>
#include <iostream>
static SDL_Event mouse(uint32_t type, int x, int y, int button = 1) {
  SDL_Event e{};
  e.type = type;
  if (type == SDL_EVENT_MOUSE_MOTION) {
    e.motion.x = x;
    e.motion.y = y;
    e.motion.xrel = 6;
    e.motion.yrel = 5;
  } else {
    e.button.x = x;
    e.button.y = y;
    e.button.button = button;
  }
  return e;
}
int main(int argc, char **argv) {
  assert(argc >= 2);
  assert(SDL_Init(SDL_INIT_VIDEO));
  {
    Editor app;
    auto root = fs::path(argv[1]);
    app.prefs = root / "appearance.txt";
    Canvas c{1024, 720, std::vector<uint32_t>(1024 * 720)};
    auto draw = [&] { app.draw(c); };
    auto key = [&](SDL_Keycode k) {
      SDL_Event e{};
      e.type = SDL_EVENT_KEY_DOWN;
      e.key.key = k;
      app.event(e);
    };
    auto type = [&](const char *t) {
      SDL_Event e{};
      e.type = SDL_EVENT_TEXT_INPUT;
      e.text.text = t;
      app.event(e);
    };
    auto drag = [&](int button, int x, int y) {
      app.event(mouse(SDL_EVENT_MOUSE_BUTTON_DOWN, x, y, button));
      app.event(mouse(SDL_EVENT_MOUSE_MOTION, x + 24, y + 12));
      app.event(mouse(SDL_EVENT_MOUSE_BUTTON_UP, x + 24, y + 12, button));
    };
    draw();
    assert(!app.creating);
    if (argc == 3) {
      app.opened(argv[2]);
      assert(app.choosing && app.expansion && !app.rememberedGame.empty());
      draw();
      app.action("load:BH01");
      assert(app.hasScene && !app.choosing);
      auto loose = root / "Loose copy.bms";
      const auto &bytes = app.doc.bytes();
      std::ofstream(loose, std::ios::binary)
          .write(reinterpret_cast<const char *>(bytes.data()), bytes.size());
      Editor copy;
      copy.opened(loose.u8string());
      assert(!copy.hasScene && copy.view.top);
      copy.opened(argv[2]);
      assert(copy.hasScene && copy.path == loose && copy.base == "BH01");
      assert(copy.doc.bytes() == bytes && !copy.dirty() && copy.templates);
      copy.action("New map");
      assert(copy.creating && copy.newKind == "New map");
    } else {
      std::vector<unsigned char> b(616 + 176 * 3 + 20096 + 16);
      b[0] = 'B';
      b[1] = 'M';
      b[2] = 'S';
      b[3] = 17;
      b[164] = 2;
      b[172] = 1;
      b[968] = 113;
      b[969] = 23;
      app.doc.loadBytes(b);
      app.reset();
    }
    draw();
    for (int i = 0; i < 8; i++) {
      app.action("menu" + to_string(i));
      draw();
      assert(app.menu == i);
      app.action("menu" + to_string(i));
    }
    for (auto s : {"Classic light",
                   "Classic dark",
                   "Graphite",
                   "Maritime",
                   "Woodland",
                   "Limestone",
                   "Reset layout",
                   "Swap Grid and Show",
                   "Behavior fields",
                   "Object fields",
                   "Objects",
                   "Library",
                   "Info",
                   "Split horizontally",
                   "Split vertically",
                   "Split view",
                   "Top View",
                   "3D View",
                   "Wireframe",
                   "Grid",
                   "Markers",
                   "Vehicles",
                   "People",
                   "Mission markers",
                   "Buildings",
                   "Minimap",
                   "Snap",
                   "Focus",
                   "Select",
                   "Move",
                   "Rotate",
                   "Height",
                   "Ground",
                   "Undo",
                   "Redo"}) {
      app.action(s);
      draw();
    }
    app.action("Find command");
    type("Split hori");
    draw();
    key(SDLK_DOWN);
    key(SDLK_UP);
    key(SDLK_BACKSPACE);
    key(SDLK_RETURN);
    assert(app.view.split && app.view.horizontal);
    draw();
    drag(1, 600, 380);
    app.action("Reset layout");
    assert(!app.view.split);
    app.action("Split view");
    assert(app.view.split && !app.view.horizontal);
    app.action("Find");
    type("Player");
    draw();
    key(SDLK_BACKSPACE);
    key(SDLK_RETURN);
    assert(app.query == "Playe");
    app.action("Objects");
    draw();
    app.action("row0");
    app.select(1, true);
    assert(app.group.size() == 2);
    app.select(1, true);
    assert(app.group.size() == 1);
    app.select(0, false);
    app.action("Info");
    app.field = 0;
    type("123.50");
    key(SDLK_BACKSPACE);
    key(SDLK_RETURN);
    assert(app.object().x == 123.5);
    app.action("Undo");
    auto count = app.doc.objects().size();
    app.action("Copy");
    app.action("Paste");
    assert(app.doc.objects().size() == count + 1);
    app.action("Delete");
    assert(app.doc.objects().size() == count);
    app.action("Paste at view center");
    app.action("Duplicate");
    assert(app.doc.objects().size() == count + 2);
    while (app.doc.canUndo())
      app.action("Undo");
    app.action("Top View");
    app.action("Focus");
    draw();
    drag(1, app.side - 2, 300);
    draw();
    assert(app.side > 260);
    drag(2, 610, 360);
    drag(3, 610, 360);
    SDL_Event wheel{};
    wheel.type = SDL_EVENT_MOUSE_WHEEL;
    wheel.wheel.y = 2;
    app.event(wheel);
    SDL_SetModState(SDL_KMOD_SHIFT);
    drag(1, 516, 264);
    SDL_SetModState(SDL_KMOD_NONE);
    app.action("Library");
    app.action("row0");
    draw();
    // Dragging the divider must not place a library object behind it.
    drag(1, app.view.divider() + 1, 345);
    assert(app.doc.objects().size() == count && app.placing >= 0);
    draw();
    drag(1, (app.viewportLeft() + app.view.divider()) / 2, 345);
    assert(app.doc.objects().size() == count + 1);
    key(SDLK_ESCAPE);
    app.action("Undo");
    app.action("Info");
    auto pane = makeCameraPane(app, true);
    pane->draw(c);
    for (int x = 10; x < 535; x += 28)
      pane->event(mouse(SDL_EVENT_MOUSE_BUTTON_DOWN, x, 15));
    for (int b : {1, 2, 3}) {
      pane->event(mouse(SDL_EVENT_MOUSE_BUTTON_DOWN, 500, 310, b));
      pane->event(mouse(SDL_EVENT_MOUSE_MOTION, 530, 340));
      pane->event(mouse(SDL_EVENT_MOUSE_BUTTON_UP, 530, 340, b));
    }
    pane->event(wheel);
    pane->draw(c);
    for (auto s : {"Controls", "Welcome", "Tutorials", "Customize...", "Scene tools",
                   "Areas", "Terrain brush", "Events", "Cinematics"}) {
      app.action(s);
      draw();
      key(SDLK_ESCAPE);
    }
    app.action("Reset layout");
    app.finish();
    app.readLayout();
    assert(app.preferredSide == 260);
    if (argc == 3) {
      app.loadCampaign(argv[2], "TS03");
      app.action("New");
      assert(app.creating);
      type("HarbourX");
      key(SDLK_BACKSPACE);
      draw();
      const auto prior = app.doc.bytes();
      std::ofstream(root / "taken.wac") << "existing";
      for (auto bad : {root / "taken.bms", root / "bad.txt", root / "gone" / "test.bms"}) {
        bool rejected = false;
        try {
          app.finishNew(bad.u8string());
        } catch (const std::exception &) {
          rejected = true;
        }
        assert(rejected && app.creating && app.doc.bytes() == prior);
        assert(!fs::exists(bad));
      }
      app.finishNew((root / "Harbour").u8string());
      assert(app.doc.title() == "Harbour" && app.doc.objects().size() == 1);
      assert(fs::is_regular_file(root / "Harbour.bms.base") && !app.dirty());
      assert(app.doc.areas() == 0 && !fs::exists(root / "Harbour.wac"));
      app.action("4 player starts");
      assert(app.doc.starts().size() == 4);
      app.action("Solo start");
      assert(app.doc.starts().size() == 1);
      app.action("Raise");
      key(SDLK_LEFTBRACKET);
      key(SDLK_RIGHTBRACKET);
      draw();
      drag(1, 600, 344);
      key(SDLK_ESCAPE);
      app.action("Water +0.5");
      app.action("Undo terrain");
      app.action("Redo terrain");
      app.action("Script");
      draw();
      key(SDLK_ESCAPE);
    }
    for (int i = 0; i < 3; ++i) {
      app.action("Place marker");
      draw();
      assert(app.markerDialog);
      app.event(mouse(SDL_EVENT_MOUSE_BUTTON_DOWN, 317 + 136 * i, 263));
      draw();
      type("0");
      key(SDLK_RETURN);
      assert(!app.markerError.empty());
      key(SDLK_BACKSPACE);
      type(i == 0 ? "2" : "1");
      key(SDLK_TAB);
      if (i == 1)
        type("6");
      if (i == 2)
        type("smoke");
      key(SDLK_TAB);
      draw();
      key(SDLK_RETURN);
      assert(app.markerPlacing);
      if (i == 0 || argc == 3) {
        draw();
        app.event(mouse(SDL_EVENT_MOUSE_BUTTON_DOWN, 584, 428));
        assert(!app.markerPlacing);
        assert(app.object().type == (i == 0 ? 6001 : i == 1 ? 6005 : 6088));
        app.action("Undo");
      } else
        key(SDLK_ESCAPE);
    }
    auto file = root / "example.bms";
    assert(app.savedAs(file.u8string()));
    assert(!app.dirty());
    app.opened(file.u8string());
    assert(app.save());
    auto baseline = fs::last_write_time(file);
    assert(app.savedAs(file.u8string()));
    assert(fs::last_write_time(file) == baseline);
    app.action("Local history");
    draw();
    key(SDLK_ESCAPE);
    app.action("4 player starts");
    assert(app.dirty());
    const auto changes = app.doc.bytes();
    auto broken = root / "broken.bms";
    fs::copy_file(file, broken);
    std::ofstream(broken.string() + ".base") << "BH";
    for (auto invalid : {broken, root / "missing.bms"}) {
      bool failed = false;
      try {
        app.opened(invalid.u8string());
      } catch (const std::exception &) {
        failed = true;
      }
      assert(failed && app.dirty() && app.path == file && app.doc.bytes() == changes);
    }
    bool failed = false;
    try {
      app.savedAs((root / "missing" / "copy.bms").u8string());
    } catch (const std::exception &) {
      failed = true;
    }
    assert(failed && app.dirty() && app.path == file && app.doc.bytes() == changes);
    assert(app.save());
    app.opened(file.u8string());
    assert(app.doc.starts().size() == 4);
    if (argc == 3) {
      app.action("New map");
      assert(app.creating && app.levelSite);
      type("Outpost");
      draw();
      app.finishNew((root / "Outpost.bms").u8string());
      assert(!app.dirty() && app.paint.visible());
      assert(app.doc.objects().size() == 1 && app.doc.starts().size() == 1);
      const auto spawn = app.doc.objects().front();
      assert(spawn.z > app.view.water);
      app.opened((root / "Outpost.bms").u8string());
      assert(app.hasScene && app.base == "TS03");
      for (int offset : {-40, 0, 40})
        assert(std::abs(app.view.ground(spawn.x + offset, spawn.y) - spawn.z) < .01);
      if (modding::available()) {
        const auto folder = root / "Mod";
        fs::create_directory(folder);
        app.action("New mod");
        assert(app.creating);
        type("HarbourMod");
        draw();
        app.finishNew((folder / "HarbourMod.bms").u8string());
        assert(app.modManager.visible() && !app.dirty());
        assert(fs::is_directory(folder / "assets"));
        assert(fs::is_regular_file(folder / "HarbourMod.mod.json"));
        assert(modding::load(app.path).enabled && app.doc.objects().size() == 1);
        draw();
      }
    }
  }
  SDL_Quit();
  std::cout << "Editor commands, selection, layout, panels, cameras and save "
               "passed\n";
}
