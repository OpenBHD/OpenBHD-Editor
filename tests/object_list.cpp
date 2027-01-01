#include "../src/interface.hpp"
#include <cassert>
#include <iostream>

// Each partition has repeated IDs by type and distinct SSNs.
static void fixture(Editor &app) {
  std::vector<unsigned char> b(616 + 176 * 36 + 20096 + 16);
  std::copy_n("BMS\x11", 4, b.begin());
  b[164] = 2;
  b[168] = 30;
  b[172] = 2;
  b[176] = 2;
  for (int i = 0; i < 36; ++i) {
    auto p = 616 + i * 176;
    int type = i < 2 ? 910 : i < 32 ? 121 : i == 32 ? 6001 : i == 33 ? 6005 : 83;
    b[p] = type & 255;
    b[p + 1] = type >> 8;
    b[p + 8] = i + 10;
    b[p + 72] = i == 31 ? 9 : 1;
    if (i == 31)
      std::copy_n("North", 5, b.begin() + p + 109);
  }
  app.doc.loadBytes(b);
  app.reset();
  app.sel = -1;
}
int main(int argc, char **argv) {
  assert(SDL_Init(SDL_INIT_VIDEO));
  {
    Editor app;
    fixture(app);
    Canvas c{960, 640, std::vector<uint32_t>(960 * 640)};
    auto draw = [&] { app.draw(c); };
    auto click = [&](int x, int y, int clicks = 1) {
      SDL_Event e{};
      e.type = SDL_EVENT_MOUSE_BUTTON_DOWN;
      e.button.button = SDL_BUTTON_LEFT;
      e.button.x = x + app.panelOrigin();
      e.button.y = y;
      e.button.clicks = clicks;
      app.event(e);
      draw();
    };
    auto type = [&](const char *text) {
      SDL_Event e{};
      e.type = SDL_EVENT_TEXT_INPUT;
      e.text.text = text;
      app.event(e);
      draw();
    };
    auto tab = [&](int kind) {
      click(10 + (kind * 2 + 1) * (app.side - 24 - (app.library ? 0 : 57)) / 12, 322);
      assert(app.category == kind && app.scroll == 0);
    };
    app.action("Objects");
    draw();
    assert(app.list && app.treeMaxScroll > 0);
    SDL_Event wheel{};
    wheel.type = SDL_EVENT_MOUSE_WHEEL;
    wheel.wheel.mouse_x = 40;
    wheel.wheel.mouse_y = 444;
    wheel.wheel.y = -100;
    app.event(wheel);
    assert(app.scroll == app.treeMaxScroll);
    draw();
    click(237, 365);
    assert(app.scroll == 0);
    int first[] = {0, 34, 0, 2, 33, 32};
    for (int i = 0; i < 6; ++i) {
      tab(i);
      click(101, 371);
      assert(app.sel == first[i]);
    }
    tab(3);
    click(212, 320);
    assert(app.objectTree && app.treeMaxScroll == 0);
    SDL_SetModState(SDL_KMOD_SHIFT);
    click(94, 371);
    SDL_SetModState(SDL_KMOD_NONE);
    assert(app.group.size() == 31 && app.treeMaxScroll > 0);
    click(42, 393);
    assert(app.group.size() == 30);
    click(42, 393);
    assert(app.group.size() == 31);
    click(87, 371);
    assert(app.treeMaxScroll == 0 && app.group.size() == 31);
    click(80, 289);
    type("Group 9");
    assert(app.query == "Group 9" && app.treeMaxScroll == 0);
    click(107, 394);
    assert(app.sel == 31 && app.group.empty());
    click(233, 289);
    assert(app.query.empty() && app.searching);
    type("north");
    click(107, 394, 2);
    assert(app.sel == 31 && !app.list);
    app.panelRight = true;
    app.panelHidden = true;
    app.action("Find");
    draw();
    assert(!app.panelHidden && app.searching);
    type("#42");
    click(107, 394);
    assert(app.sel == 32);
    app.action("Library");
    draw();
    assert(!app.treeMaxScroll);
    tab(2);
    click(72, 370);
    assert(app.placing == 0);
    click(72, 370, 2);
    assert(app.placing < 0 && !app.modeling && !app.notice.empty());
    app.action("Classic light");
    app.action("Objects");
    draw();
    tab(5);
    click(95, 391);
    assert(app.sel == 32 && !app.doc.dirty());
    if (argc > 1) {
      app.panelRight = false;
      app.loadCampaign(argv[1], "BH01");
      app.action("Objects");
      app.objectTree = true;
      draw();
      if (argc > 2)
        std::ofstream(argv[2], std::ios::binary)
            .write(reinterpret_cast<char *>(c.pixels.data()), c.pixels.size() * 4);
    }
  }
  SDL_Quit();
  std::cout << "Object list, category, tree and selection checks passed\n";
}
