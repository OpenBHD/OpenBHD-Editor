#include "../src/platform.hpp"
#include <iostream>
#include <stdexcept>

static void check(bool ok) {
  if (!ok)
    throw std::runtime_error("Auxiliary window check failed");
}
struct Pane : AuxiliaryPane {
  static inline int keys = 0, frames = 0, destroyed = 0;
  ~Pane() { ++destroyed; }
  void event(const SDL_Event &e) override {
    if (e.type == SDL_EVENT_KEY_DOWN) {
      check(e.key.key == SDLK_TAB);
      keys++;
      check(SDL_SetWindowSize(SDL_GetWindowFromID(e.key.windowID), 752, 428));
    }
  }
  void draw(Canvas &c) override {
    ++frames;
    check(c.w >= 480 && c.h >= 320);
    int n = 0;
    auto windows = SDL_GetWindows(&n);
    SDL_Window *w = nullptr;
    for (int i = 0; i < n; i++)
      if (std::string(SDL_GetWindowTitle(windows[i])) == "Extra")
        w = windows[i];
    check(w);
    SDL_free(windows);
    if (frames == 1) {
      SDL_Event e{};
      e.type = SDL_EVENT_KEY_DOWN;
      e.key.windowID = SDL_GetWindowID(w);
      e.key.key = SDLK_TAB;
      check(SDL_PushEvent(&e));
    } else if (destroyed == 0) {
      if (c.w != 752 || c.h != 428)
        return;
      SDL_Event e{};
      e.type = SDL_EVENT_WINDOW_CLOSE_REQUESTED;
      e.window.windowID = SDL_GetWindowID(w);
      check(SDL_PushEvent(&e));
      // A queued close for the disposed window must never quit the editor.
      check(SDL_PushEvent(&e));
    } else {
      SDL_Event e{};
      e.type = SDL_EVENT_QUIT;
      check(SDL_PushEvent(&e));
    }
  }
};
struct Test : App {
  int openedCount = 0;
  void draw(Canvas &) override {
    if (!auxiliaryOpen()) {
      ++openedCount;
      openAuxiliary("Extra", std::make_unique<Pane>());
    }
  }
  void shutdown() override { check(!auxiliaryOpen()); }
  void event(const SDL_Event &e) override {
    check(e.type != SDL_EVENT_KEY_DOWN);
  }
  bool dirty() const override { return false; }
  bool save() override { return false; }
  void opened(const std::string &) override { check(false); }
  bool savedAs(const std::string &) override { return false; }
};
int main() {
  Test app;
  int status = run(app, "Primary");
  check(status == 0 && !SDL_WasInit(SDL_INIT_VIDEO));
  check(app.openedCount == 2 && Pane::keys == 1 && Pane::destroyed == 2 &&
        Pane::frames >= 3);
  std::cout << "Secondary window resize, input isolation, stale close, reopen, "
               "quit passed\n";
}
