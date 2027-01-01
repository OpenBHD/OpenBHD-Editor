#include "../src/interface.hpp"
#include <cassert>
#include <iostream>
#include <random>

int main() {
  SDL_SetHint(SDL_HINT_VIDEO_DRIVER, "dummy");
  if (!SDL_Init(SDL_INIT_VIDEO))
    throw std::runtime_error(SDL_GetError());
  auto dir =
      fs::temp_directory_path() / ("openbhd-dock-" + to_string(std::random_device{}()));
  if (!fs::create_directory(dir))
    return 2;
  {
    Editor app;
    app.prefs = dir / "appearance.txt";
    std::ofstream(dir / "layout.txt") << "280 0 3 2 0\n";
    app.readLayout();
    assert(app.preferredSide == 280 && !app.panelHidden && !app.panelRight);
    std::vector<unsigned char> b(616 + 176 + 20096 + 16);
    b[0] = 'B';
    b[1] = 'M';
    b[2] = 'S';
    b[3] = 17;
    b[168] = 1;
    app.doc.loadBytes(std::move(b));
    app.reset();
    Canvas c{1024, 720, std::vector<uint32_t>(1024 * 720)};
    auto draw = [&] { app.draw(c); };
    auto mouse = [&](Uint32 type, int x, int y, int count = 1) {
      SDL_Event e{};
      e.type = type;
      if (type == SDL_EVENT_MOUSE_MOTION) {
        e.motion.x = x;
        e.motion.y = y;
      } else {
        e.button.x = x;
        e.button.y = y;
        e.button.button = SDL_BUTTON_LEFT;
        e.button.clicks = count;
      }
      app.event(e);
    };
    auto drag = [&](int x, int y, int tx, int ty) {
      draw();
      mouse(SDL_EVENT_MOUSE_BUTTON_DOWN, x, y);
      mouse(SDL_EVENT_MOUSE_MOTION, tx, ty);
      mouse(SDL_EVENT_MOUSE_BUTTON_UP, tx, ty);
      draw();
    };
    auto click = [&](int x, int y, int clicks = 1) {
      draw();
      mouse(SDL_EVENT_MOUSE_BUTTON_DOWN, x, y, clicks);
      mouse(SDL_EVENT_MOUSE_BUTTON_UP, x, y);
      draw();
    };
    draw();
    assert(app.inPanel(279, 170) && app.inViewport(280, 170));
    app.action("Move tools to other side");
    draw();
    assert(app.inPanel(744, 200) && app.inViewport(743, 200) &&
           app.onPanelGrip(746, 230));
    click(app.panelOrigin() + 22, app.bar + 32);
    assert(app.view.grid);
    click(app.panelOrigin() + 23, app.bar + 15);
    assert(app.gridCollapsed);
    click(app.panelOrigin() + 23, app.bar + 41);
    assert(app.showCollapsed);
    click(app.panelOrigin() + 120, app.bar + 65);
    assert(app.list);
    app.action("Info");
    drag(746, 224, 696, 224);
    assert(app.side == 330 && app.viewportRight() == 694);
    app.action("Split vertically");
    draw();
    int divider = app.view.divider();
    drag(divider + 1, 165, 246, 165);
    assert(app.view.splitRatio > .34 && app.view.splitRatio < .37);
    click(696, 200, 2);
    assert(app.side == 260 && app.view.splitRatio < .37);
    click(app.view.divider() + 1, 159, 2);
    assert(app.view.splitRatio == .5);
    app.action("Split horizontally");
    draw();
    drag(297, app.view.divider() + 1, 297, 300);
    assert(app.view.splitRatio > .36 && app.view.splitRatio < .39);
    app.action("Single view");
    app.action("Toggle side panel");
    draw();
    assert(app.panelHidden && app.inViewport(1, 186) && app.inViewport(1023, 186));
    app.action("Minimap");
    draw();
    for (int corner = 0; corner < 4; ++corner) {
      int x = corner < 2 ? c.w - 20 : 20;
      int y = corner == 1 || corner == 2 ? c.h - 47 : app.bar + 20;
      assert(app.view.inMap(x, y));
      app.action("Move minimap");
      draw();
    }
    app.action("Move minimap");
    app.flushLayout();
    Editor copy;
    copy.prefs = app.prefs;
    copy.readLayout();
    assert(copy.mapCorner == 1 && copy.view.minimap && copy.panelRight &&
           copy.panelHidden);
    assert(copy.gridCollapsed && copy.showCollapsed);
    app.action("Reset layout");
    draw();
    assert(!app.panelRight && !app.panelHidden && !app.showCollapsed &&
           !app.gridCollapsed && !app.view.minimap);
    drag(258, 303, 328, 303);
    assert(app.side == 330);
    app.flushLayout();
    copy.readLayout();
    assert(!copy.panelRight && !copy.panelHidden && copy.preferredSide == 330);
  }
  fs::remove(dir / "layout.txt");
  fs::remove(dir);
  SDL_Quit();
  std::cout << "Inspector docking, resizing, split and map corners passed\n";
}
