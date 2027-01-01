#include "../src/interface.hpp"
#include <cassert>
#include <iostream>
#include <stdexcept>

int main() {
  SDL_SetHint(SDL_HINT_VIDEO_DRIVER, "dummy");
  if (!SDL_Init(SDL_INIT_VIDEO))
    throw std::runtime_error(SDL_GetError());
  editor::Document doc;
  Navigation::Bytes b(616 + 20096 + 16);
  b[0] = 'B';
  b[1] = 'M';
  b[2] = 'S';
  b[3] = 17;
  doc.loadBytes(std::move(b));
  doc.replaceArea(0, {1, 20 * 65536, 28 * 65536, 0, 8 * 65536, 0, 0, 0});
  Canvas c{960, 640, std::vector<uint32_t>(960 * 640)};
  View v;
  Navigation nav;
  auto draw = [&] { nav.draw(c, colors[0], v, doc); };
  auto click = [&](int x, int y, SDL_Keymod mod = SDL_KMOD_NONE, int count = 1) {
    draw();
    SDL_SetModState(mod);
    SDL_Event e{};
    e.type = SDL_EVENT_MOUSE_BUTTON_DOWN;
    e.button.button = SDL_BUTTON_LEFT;
    e.button.x = x;
    e.button.y = y;
    e.button.clicks = count;
    nav.event(e, v, doc);
    SDL_SetModState(SDL_KMOD_NONE);
  };
  auto key = [&](SDL_Keycode k, SDL_Keymod mod = SDL_KMOD_NONE) {
    SDL_Event e{};
    e.type = SDL_EVENT_KEY_DOWN;
    e.key.key = k;
    e.key.mod = mod;
    nav.event(e, v, doc);
  };
  auto edit = [&](int x, int y, const char *s) {
    click(x, y);
    SDL_Event e{};
    e.type = SDL_EVENT_TEXT_INPUT;
    e.text.text = s;
    nav.event(e, v, doc);
    draw();
    key(SDLK_RETURN);
  };
  auto drag = [&](SDL_MouseButtonFlags state) {
    SDL_Event e{};
    e.type = SDL_EVENT_MOUSE_MOTION;
    e.motion.state = state;
    e.motion.xrel = 10;
    e.motion.yrel = 6;
    nav.event(e, v, doc);
  };
  nav.open(v, doc);
  assert(nav.visible() && !nav.dirty());
  click(44, 255);
  assert(nav.graph().nodes.size() == 1);
  // The viewport is 658 by 542. Adding a node also centres the camera on it.
  click(679, 307, SDL_KMOD_SHIFT);
  assert(nav.graph().nodes.size() == 2 && nav.graph().nodes[1].x > 5);
  click(583, 307, SDL_KMOD_CTRL);
  assert(nav.graph().nodes[0].has(1) && nav.graph().nodes[1].has(0));
  click(583, 307, SDL_KMOD_CTRL);
  assert(!nav.graph().nodes[0].has(1));
  click(583, 307, SDL_KMOD_NONE, 2);
  click(666, 307, SDL_KMOD_SHIFT | SDL_KMOD_ALT);
  assert(nav.graph().nodes.size() == 2 && nav.graph().nodes[0].x > 1);
  edit(94, 56, "0");
  edit(94, 85, "-2.5");
  edit(249, 85, "1");
  edit(94, 114, "0.5");
  edit(94, 140, "5");
  edit(249, 140, "2.25");
  edit(94, 169, "3");
  edit(249, 169, "6");
  edit(94, 196, "7");
  edit(249, 196, "8");
  edit(94, 226, "9");
  const auto node = nav.graph().nodes[0];
  assert(node.x == -2.5 && node.y == 1 && node.z == .5);
  assert((node.meta == std::array<uint8_t, 7>{5, 6, 3, 36, 7, 8, 9}));
  edit(94, 140, "256");
  assert(!nav.commitPending(doc));
  key(SDLK_BACKSPACE);
  key(SDLK_ESCAPE);
  assert(nav.graph().nodes[0].meta[0] == 5);
  edit(94, 315, "11");
  click(42, 344);
  click(215, 346);
  assert(nav.graph().nodes[0].meta[2] == 11 && nav.graph().zones[11][0] == 2);
  click(117, 346);
  click(231, 55);
  click(166, 55);
  click(210, 113);
  click(117, 346);
  key(SDLK_F);
  edit(94, 406, "2");
  edit(249, 406, "6");
  click(64, 435);
  auto before = nav.graph().nodes.size();
  assert(before > 2);
  click(227, 435);
  assert(nav.graph().nodes.size() > before);
  edit(94, 466, "0");
  before = nav.graph().nodes.size();
  click(224, 465);
  assert(nav.graph().nodes.size() == before + 25);
  edit(94, 520, "4");
  click(224, 523);
  click(43, 552);
  click(217, 552);
  auto original = nav.graph().encode();
  key(SDLK_INSERT);
  key(SDLK_DELETE);
  assert(nav.graph().encode() == original);
  key(SDLK_Z, SDL_KMOD_CTRL);
  assert(nav.graph().nodes.size() == before + 26);
  key(SDLK_Y, SDL_KMOD_CTRL);
  assert(nav.graph().encode() == original);
  click(54, 587);
  click(213, 587);
  assert(nav.graph().encode() == original);
  drag(SDL_BUTTON_MMASK);
  drag(SDL_BUTTON_RMASK);
  click(378, 15);
  drag(SDL_BUTTON_RMASK);
  SDL_Event e{};
  e.type = SDL_EVENT_MOUSE_WHEEL;
  e.wheel.y = 2;
  nav.event(e, v, doc);
  for (int x : {435, 500, 575, 650, 710, 820})
    click(x, 15);
  key(SDLK_TAB);
  click(321, 15);
  draw();
  click(942, 14);
  assert(!nav.visible() && nav.dirty());
  nav.open(v, doc);
  c = {1280, 720, std::vector<uint32_t>(1280 * 720)};
  nav.draw(c, colors[4], v, doc);
  key(SDLK_ESCAPE);
  assert(!nav.visible() && nav.graph().encode() == original);
  SDL_Quit();
  std::cout << "Navigation controls, graph edits and camera passed\n";
}
