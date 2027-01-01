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
    const double mapScale = app.view.mapMetersPerPixel(),
                 startDistance = app.view.distance;
    SDL_Event zoom{};
    zoom.type = SDL_EVENT_MOUSE_WHEEL;
    zoom.wheel.mouse_x = c.w - 40;
    zoom.wheel.mouse_y = app.bar + 40;
    zoom.wheel.y = 1;
    app.event(zoom);
    draw();
    assert(app.view.distance == startDistance &&
           app.view.mapMetersPerPixel() < mapScale);
    const auto mapStart = app.view.x;
    drag(c.w - 50, app.bar + 40, c.w - 60, app.bar + 40);
    assert(app.view.x > mapStart && !app.mapDrag);
    click(c.w - 50, app.bar + 40);
    assert(app.view.y > 0);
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
    auto baseline = Workspace(app).encode();
    app.action("Customize layout");
    draw();
    auto &dialog = app.workspace;
    auto press = [&](int x, int y) { click(dialog.x + x, dialog.y + y); };
    auto key = [&](SDL_Keycode k) {
      SDL_Event ev{};
      ev.type = SDL_EVENT_KEY_DOWN;
      ev.key.key = k;
      app.event(ev);
    };
    key(SDLK_RIGHT);
    key(SDLK_TAB);
    key(SDLK_RIGHT);
    assert(app.panelRight && app.preferredSide == 338);
    press(360, 433);
    key(SDLK_ESCAPE);
    assert(!dialog.saved[0] && Workspace(app).encode() == baseline);
    app.action("Customize layout");
    draw();
    drag(dialog.x + 22, dialog.y + 12, 62, 42);
    assert(dialog.x == 40 && dialog.y == 30);
    for (int i = 0; i < 12; ++i)
      dialog.step(app, i, 1);
    dialog.step(app, 5, 1);
    assert(app.view.dual && app.view.split && app.view.reverse && app.view.horizontal);
    auto saved = Workspace(app).encode();
    press(360, 433);
    press(55, 506);
    assert(!app.view.split);
    press(131, 433);
    press(360, 433);
    press(96, 433);
    press(241, 433);
    assert(Workspace(app).encode() == saved);
    key(SDLK_RETURN);
    copy.readLayout();
    assert(Workspace(copy).encode() == saved &&
           copy.workspace.saved[0]->encode() == saved);
    assert(copy.workspace.saved[1]->encode() == Workspace{}.encode() &&
           !copy.workspace.saved[2]);
    draw();
    const int x = 490, y = 100;
    auto &other = app.view.cameraAt(x, y);
    assert(&other != &app.view);
    auto yaw = app.view.yaw, distance = app.view.distance;
    SDL_Event wheel{};
    wheel.type = SDL_EVENT_MOUSE_WHEEL;
    wheel.wheel.y = 1;
    wheel.wheel.mouse_x = x;
    wheel.wheel.mouse_y = y;
    app.event(wheel);
    assert(other.distance < distance && app.view.distance == distance);
    app.action("Swap cameras");
    assert(app.view.yaw != yaw && other.yaw == yaw);
    app.action("Reverse panes");
    draw();
    assert(&app.view.cameraAt(x, y) == &app.view);
    app.action("Dual cameras");
    assert(!app.view.dual);
    assert(!Workspace::parse(saved + " trailing"));
    assert(!Workspace::parse("270 0 2 1 1 0 0 0 0 0 0 1 0 nan 180 0 1"));
    assert(!Workspace::parse("270 0 2 1 1 0 0 0 0 0 0 1 0 0.5 4096 0 1"));
    assert(Workspace::parse("270 0 2 1 1 0 0 0 0 0 0", true));
    app.action("Customize layout");
    draw();
    key(SDLK_RIGHT);
    app.finish();
    copy.readLayout();
    assert(copy.panelRight == dialog.previous.right &&
           copy.panelHidden == dialog.previous.hidden);
  }
  fs::remove(dir / "layout.txt");
  fs::remove(dir);
  SDL_Quit();
  std::cout << "Inspector docking, resizing, split and map corners passed\n";
}
