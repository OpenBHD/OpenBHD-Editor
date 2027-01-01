#include "../src/versions.hpp"
#include "../src/interface.hpp"
#include <cassert>
#include <iostream>

int main(int argc, char **argv) {
  assert(argc == 2);
  fs::path root = fs::path(argv[1]) / "versions";
  auto dir = root / "mission", prefs = root / "preferences" / "appearance.txt",
       mission = dir / "test.bms";
  fs::create_directories(prefs.parent_path());
  fs::create_directories(dir / "assets");
  std::ofstream(mission) << "original";
  std::ofstream(dir / "assets" / "model.glb") << "model";
  std::ofstream(dir / "sample.wav") << "audio";
  std::ofstream(dir / "archive.pff") << "archive";
  Versions panel;
  Canvas canvas{960, 640, std::vector<uint32_t>(960 * 640)};
  auto click = [&](int x, int y) {
    panel.draw(canvas, colors[4]);
    SDL_Event e{};
    e.type = SDL_EVENT_MOUSE_BUTTON_DOWN;
    e.button.button = SDL_BUTTON_LEFT;
    e.button.x = x;
    e.button.y = y;
    panel.event(e);
  };
  auto create = [&](const char *s) {
    click(180, 60);
    SDL_Event e{};
    e.type = SDL_EVENT_TEXT_INPUT;
    e.text.text = s;
    panel.event(e);
    click(810, 60);
  };
  bool blocked = false;
  try {
    panel.open(prefs, mission, true);
  } catch (const std::runtime_error &) {
    blocked = true;
  }
  assert(blocked && !panel.visible());
  panel.open(prefs, mission, false);
  click(475, 395);
  assert(!panel.visible());
  assert(!fs::exists(root / "preferences" / "history"));
  panel.open(prefs, mission, false);
  click(630, 395);
  click(618, 125);
  create("Add model");
  editor::History history;
  history.open(prefs, mission, {"assets/model.glb"});
  auto list = history.list();
  assert(list.size() == 1 && list[0].message == "Add model");
  assert(history.compare(list[0].id).empty());
  std::ofstream(mission) << "changed";
  click(184, 395);
  assert(history.compare(list[0].id).size() == 1);
  create("Adjust model");
  assert(history.list().size() == 2);
  click(44, 395);
  click(240, 149);
  click(193, 395);
  click(390, 395);
  auto copy = dir / ("test-restore-" + list[0].id.substr(0, 10));
  assert(fs::exists(copy / "assets" / "model.glb"));
  assert(!fs::exists(copy / "archive.pff") && !fs::exists(copy / "sample.wav"));
  string value;
  std::ifstream(copy / "test.bms") >> value;
  assert(value == "original");
  std::ifstream(mission) >> value;
  assert(value == "changed");
  click(940, 16);
  assert(!panel.visible());
  panel.open(prefs, mission, false);
  click(620, 411);
  panel.draw(canvas, colors[0]);
  assert(panel.visible() && history.list().size() == 2);
  std::cout << "Local history consent, asset selection, checkpoint and restore "
               "passed\n";
}
