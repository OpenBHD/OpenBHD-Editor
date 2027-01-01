#include "../src/events.hpp"
#include "../src/interface.hpp"
#include <cassert>
#include <iostream>
using namespace editor;
template <class F> void rejects(F fn) {
  try {
    fn();
  } catch (const std::runtime_error &) {
    return;
  }
  throw std::runtime_error("Bad event accepted");
}
int main() {
  constexpr size_t table = 616 + 20096;
  std::vector<unsigned char> b(table + 12 + 4 + 36, 0);
  b[0] = 'B';
  b[1] = 'M';
  b[2] = 'S';
  b[3] = 17;
  b[table + 12] = 1;
  b.back() = 219;
  Document d;
  d.loadBytes(b);
  EventData first;
  first.actions.push_back({0, 35, 0, 1, 1, -1, -1, 0});
  first.triggers.push_back({0, 2, 10, 10000, 1, -1, -1, 0});
  d.replaceEventData(0, first);
  auto second = first;
  second.actions[0][7] = INT32_MIN;
  second.triggers[0][3] = 19;
  d.replaceEventData(1, second);
  b = d.bytes();
  b[table + 12 + 20] = 12;
  b[table + 12 + 23] = 240;
  d.loadBytes(b);
  d.replaceEventData(0, d.eventData(0));
  assert(!d.dirty() && !d.canUndo());
  first.triggers.clear();
  first.actions.push_back({0, 8, 0, -1, -1, -1, -1, INT32_MAX});
  first.delay = 128;
  first.interval = 123;
  first.flags = 1;
  d.replaceEventData(0, first);
  assert(d.events() == 2 && d.eventData(1).actions == second.actions &&
         d.eventData(1).triggers == second.triggers);
  assert(d.eventData(0).delay == 128 && d.eventData(0).interval == 123 &&
         d.eventData(0).flags == 1);
  assert(d.bytes()[table + 32] == 12 && d.bytes()[table + 35] == 240 &&
         d.bytes().back() == 219);
  d.undo();
  assert(d.bytes() == b);
  d.redo();
  assert(d.eventData(0).actions == first.actions);
  first.interval = 0;
  rejects([&] { d.replaceEventData(0, first); });
  first.flags = 2;
  first.triggers = second.triggers;
  rejects([&] { d.replaceEventData(0, first); });
  first.flags = 0;
  first.actions.resize(256);
  rejects([&] { d.replaceEventData(0, first); });
  rejects([&] { d.replaceEventData(2, {}); });
  Events panel;
  Canvas canvas{960, 640, std::vector<uint32_t>(960 * 640)};
  panel.open(d);
  auto click = [&](int x, int y) {
    panel.draw(canvas, colors[0]);
    SDL_Event e{};
    e.type = SDL_EVENT_MOUSE_BUTTON_DOWN;
    e.button.button = SDL_BUTTON_LEFT;
    e.button.x = x;
    e.button.y = y;
    panel.event(e);
  };
  click(25, 50);
  click(350, 95);
  click(690, 95);
  click(340 + 63 * 3 + 3, 183);
  SDL_Event input{};
  input.type = SDL_EVENT_TEXT_INPUT;
  input.text.text = "61";
  panel.event(input);
  assert(panel.dirty());
  assert(panel.commitPending());
  assert(!panel.dirty());
  assert(d.events() == 3 && d.eventData(2).actions.at(0)[3] == 61);
  d.undo();
  assert(d.events() == 2 && d.bytes().back() == 219);
  std::cout
      << "Event tables, opaque headers, trailer, records and undo passed\n";
}
