#include "../src/campaign.hpp"
#include "../src/document.hpp"
#include "../src/platform.hpp"
#include "../src/renderer.hpp"
#include "../src/view.hpp"
#include <algorithm>
#include <cassert>
#include <chrono>
#include <cmath>
#include <iostream>
#include <string>
using Clock = std::chrono::steady_clock;

int main(int argc, char **argv) {
  assert(SDL_Init(SDL_INIT_VIDEO));
  constexpr int w = 800, h = 480;
  Canvas canvas{w, h, std::vector<uint32_t>(w * h)};
  editor::Document d;
  View view;
  if (argc == 4 && std::string(argv[1]) == "--startup") {
    preview::restore(std::filesystem::path(argv[2]) / "appearance.txt");
    for (int frame = 0; frame < 2; ++frame) {
      view.yaw += 10;
      view.draw(canvas, 0, 0, w, h, d, -1);
      std::cout << preview::preference() << " started " << preview::status() << std::endl;
      assert(preview::name() == argv[3]);
    }
    preview::change("Software");
    SDL_Quit();
    return 0;
  }
  int failures = 0;
  auto compare = [&](const std::string &name, int selected) {
    auto start = Clock::now();
    preview::change("Software");
    view.draw(canvas, 0, 0, w, h, d, selected);
    auto cpu = Clock::now();
    auto pixels = canvas.pixels;
    std::vector<int> ids;
    for (int y = 0; y < h; ++y)
      for (int x = 0; x < w; ++x)
        ids.push_back(view.pick(x, y));
    for (auto api : {"Vulkan", "OpenGL"}) {
      preview::change(api);
      auto startGpu = Clock::now();
      view.draw(canvas, 0, 0, w, h, d, selected);
      auto end = Clock::now();
      assert(preview::name() == api);
      double error = 0;
      int mismatch = 0;
      for (int n = 0; n < w * h; ++n) {
        for (int s : {0, 8, 16})
          error += std::abs(int((canvas.pixels[n] >> s) & 255) -
                            int((pixels[n] >> s) & 255));
        mismatch += view.pick(n % w, n / w) != ids[n];
      }
      error /= w * h * 3;
      std::cout
          << api << " " << name << " mean RGB error " << error
          << " picking differences " << mismatch << " of " << w * h
          << " CPU ms "
          << std::chrono::duration<double, std::milli>(cpu - start).count()
          << " GPU including startup ms "
          << std::chrono::duration<double, std::milli>(end - startGpu).count()
          << std::endl;
      if (error > 2.0 || mismatch > w * h / 100)
        ++failures;
      if (selected >= 0 && !view.split)
        assert(view.pick(w / 2, h / 2) == selected);
    }
  };
  view.grid = true;
  view.spacing = 5;
  compare("empty", -1);
  if (argc > 1) {
    for (int a = 2; a < argc; ++a) {
      std::string name = argv[a];
      view = View{};
      assert(importCampaign(argv[1], name, d, view));
      auto &objects = d.objects();
      auto start = std::find_if(objects.begin(), objects.end(),
                                [](auto &o) { return o.type == 6001; });
      assert(start != objects.end());
      int sel = int(start - objects.begin());
      view.focus(start->x, start->y, start->z);
      compare(name, sel);
      view.top = true;
      view.grid = true;
      view.spacing = 5;
      compare(name + " map", sel);
      view.top = false;
      view.grid = false;
      view.split = view.minimap = true;
      compare(name + " split", sel);
      view.horizontal = true;
      view.splitRatio = .39;
      compare(name + " horizontal", sel);
      view.dual = view.reverse = true;
      compare(name + " dual", sel);
      view.swapCameras();
      compare(name + " swapped", sel);
    }
  }
  preview::change("Software");
  SDL_Quit();
  return failures ? 1 : 0;
}
