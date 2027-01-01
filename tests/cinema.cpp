#include "../src/cinema.hpp"
#include "../src/interface.hpp"
#ifdef OPENBHD_ENGINE
#include "cinematics.hpp"
#endif
#include <cassert>
#include <iostream>
template <class Fn> void reject(Fn fn) {
  try {
    fn();
  } catch (const std::exception &) {
    return;
  }
  throw std::runtime_error("Invalid sequence accepted");
}
int main(int argc, char **argv) {
  assert(argc == 2);
  assert(SDL_Init(SDL_INIT_VIDEO));
  auto path = fs::path(argv[1]) / "mission.bms";
  auto tracks = Cinema::decode(
      "BHDCINE1\nintro\t0\t0\t20\t350\t-"
      "20\t4\tlinear\t\tFirst\nintro\t100\t10\t20\t10\t0\t2\thold\t\tLast\noutr"
      "o\t10\t2\t3\t80\t0\t3\tsmooth\t\tVictory\ncue\t2\t0\t3\t\tMove out\n",
      1);
  assert(tracks[0].size() == 2 && tracks[1].size() == 1 &&
         tracks[2].size() == 1);
  auto pose = Cinema::blend(tracks[0][0], tracks[0][1], .5);
  assert(pose.x == 50 && pose.yaw == 360 && pose.pitch == -10);
  assert(Cinema::blend(tracks[0][1], tracks[0][0], .5).x == 100);
  auto bytes = Cinema::encode(tracks, 1);
  assert(Cinema::encode(Cinema::decode(bytes, 1), 1) == bytes);
  reject([&] { Cinema::decode(bytes, 0); });
  reject([&] {
    Cinema::decode("BHDCINE1\ncue\t0\t-1\t3\t../bad.wav\ttest\n", 0);
  });
  reject([&] { Cinema::decode("BHDCINE1\ncue\tnan\t-1\t3\t\ttest\n", 0); });
  tracks[0][1].duration = .1;
  reject([&] { Cinema::encode(tracks, 1); });
  View view;
  view.distance = 50;
  view.pitch = 30;
  view.yaw = 0;
  assert(std::abs(Cinema::capture(view).z - 25) < 1e-5);
  Cinema panel;
  editor::Document doc;
  Canvas canvas{960, 640, std::vector<uint32_t>(960 * 640)};
  panel.open(view, 0, path);
  auto click = [&](int x, int y) {
    panel.draw(canvas, colors[4], view, doc);
    SDL_Event e{};
    e.type = SDL_EVENT_MOUSE_BUTTON_DOWN;
    e.button.button = SDL_BUTTON_LEFT;
    e.button.x = x;
    e.button.y = y;
    panel.event(e, view);
  };
  click(54, 274);
  SDL_Event key{};
  key.type = SDL_EVENT_KEY_DOWN;
  key.key.key = SDLK_W;
  panel.event(key, view);
  click(54, 274);
  assert(panel.tracks()[0][1].y > panel.tracks()[0][0].y);
  click(450, 552);
  SDL_Event input{};
  input.type = SDL_EVENT_TEXT_INPUT;
  input.text.text = "Proceed";
  panel.event(input, view);
  click(380, 522);
  assert(panel.playing());
  panel.draw(canvas, colors[4], view, doc);
  click(183, 55);
  click(58, 271);
  click(247, 59);
  click(59, 276);
  assert(panel.dirty() && !panel.playing());
  panel.save(path, 0);
  assert(!panel.dirty());
  Cinema reload;
  reload.load(path, 0);
  assert(reload.tracks()[0].size() == 2 &&
         reload.tracks()[0][1].subtitle == "Proceed");
  assert(reload.tracks()[1].size() == 1 &&
         reload.tracks()[2].at(0).event == -1);
#ifdef OPENBHD_ENGINE
  auto film = bhd::cine::Film::load(path, 0);
  assert(film.intro.size() == 2 && film.outro.size() == 1 &&
         film.cues.size() == 1);
#endif
  key.key.key = SDLK_ESCAPE;
  panel.event(key, view);
  assert(!panel.visible() && view.pitch == 30 && view.yaw == 0);
  SDL_Quit();
  std::cout << "Cinematic capture, interpolation, cues, playback and file "
               "checks passed\n";
}
