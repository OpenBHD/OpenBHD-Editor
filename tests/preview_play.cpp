#include "../src/interface.hpp"
#include "../src/renderer.hpp"
#include <cassert>
#include <iostream>

int main(int argc, char **argv) {
  SDL_SetHintWithPriority(SDL_HINT_AUDIO_DRIVER, "dummy", SDL_HINT_OVERRIDE);
  const bool vulkan = argc == 3 && std::string(argv[2]) == "--vulkan";
  assert((argc == 2 || vulkan) && SDL_Init(SDL_INIT_VIDEO));
  if (vulkan) preview::change("Vulkan");
  {
    Editor app;
    app.loadCampaign(argv[1], "BH01");
    app.setStarts(2);
    auto before = app.doc.bytes();
    Canvas c{960, 640, std::vector<uint32_t>(960 * 640)};
    auto key = [&](SDL_Keycode k, SDL_Keymod mod = 0) {
      SDL_Event e{};
      e.type = SDL_EVENT_KEY_DOWN;
      e.key.key = k;
      e.key.mod = mod;
      app.event(e);
    };
    auto click = [&](int x, int y = 18) {
      SDL_Event e{};
      e.type = SDL_EVENT_MOUSE_BUTTON_DOWN;
      e.button.button = SDL_BUTTON_LEFT;
      e.button.x = x;
      e.button.y = y;
      app.event(e);
    };
    app.draw(c);
    key(SDLK_F7);
    assert(app.play.playing());
    app.advance();
    app.draw(c);
    if (vulkan) assert(app.play.accelerated());
    Canvas tiny{80, 32, std::vector<uint32_t>(80 * 32)};
    app.draw(tiny);
    app.draw(c);
    auto frame = c.pixels;
    assert(app.play.ticks() == 1);
    key(SDLK_P);
    app.advance();
    app.draw(c);
    assert(!app.animating() && app.play.ticks() == 1 && frame != c.pixels);
    frame = c.pixels;
    key(SDLK_W);
    app.advance();
    app.draw(c);
    assert(c.pixels == frame);
    // Both visibility modes must render at the same paused tick.
    click(70, 174);
    app.draw(c);
    auto fog = c.pixels;
    bool changed = false;
    for (int y = 43; y < c.h - 31; ++y)
      for (int x = 225; x < c.w; ++x)
        changed |= frame[y*c.w+x] != fog[y*c.w+x];
    assert(changed && app.play.ticks() == 1);
    click(70, 174);
    app.draw(c);
    assert(frame == c.pixels && before == app.doc.bytes());
    click(171, 174);
    app.draw(c);
    assert(!app.animating() && app.play.ticks() == 1);
    click(171, 174);
    key(SDLK_F10);
    assert(app.play.ticks() == 2);
    click(546);
    assert(app.play.ticks() == 3);
    click(452);
    assert(app.play.playing());
    for (auto k : {SDLK_W, SDLK_N, SDLK_LEFT, SDLK_R, SDLK_D}) {
      key(k);
      app.advance();
    }
    assert(app.play.ticks() == 8);
    SDL_Event lost{};
    lost.type = SDL_EVENT_WINDOW_FOCUS_LOST;
    app.event(lost);
    assert(!app.play.playing());
    key(SDLK_F6);
    app.draw(c);
    assert(app.play.ticks() == 0);
    click(650);
    assert(app.play.playing());
    click(904);
    assert(!app.play.visible());
    key(SDLK_F7);
    lost.type = SDL_EVENT_WINDOW_MINIMIZED;
    app.event(lost);
    assert(!app.play.playing());
    key(SDLK_PAUSE);
    assert(app.play.playing());
    key(SDLK_F5, SDL_KMOD_SHIFT);
    assert(!app.play.visible() && before == app.doc.bytes());
    app.profile.open(app);
    key(SDLK_M);
    app.draw(c);
    assert(app.profile.csv().find(",mission,60,") != std::string::npos);
    assert(!SDL_WasInit(SDL_INIT_AUDIO));
    key(SDLK_ESCAPE);
  }
  preview::change("Software");
  SDL_Quit();
  std::cout << "Viewport playtest controls, pause, step, focus loss and stop passed\n";
}
