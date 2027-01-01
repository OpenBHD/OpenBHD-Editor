#include "../src/gpu.hpp"
#ifdef OPENBHD_GL
#include "../src/glscene.hpp"
using Pass = GlScene;
#else
using Pass = GpuScene;
#endif
#include "../src/platform.hpp"
#include "../src/surface.hpp"
#include <cassert>
#include <cmath>
#include <iostream>

#ifdef OPENBHD_ENGINE
#include "../src/campaign.hpp"
#include "../src/document.hpp"
#include "../src/view.hpp"
#include <algorithm>
#include <chrono>
static void compare(const char *path, const char *code) {
  View view;
  editor::Document doc;
  assert(importCampaign(path, code, doc, view));
  auto &objects = doc.objects();
  auto start = std::find_if(objects.begin(), objects.end(),
                            [](const auto &o) { return o.type == 6001; });
  assert(start != objects.end());
  view.focus(start->x, start->y, start->z);
  constexpr int w = 1024, h = 576;
  Canvas cpu{w, h, std::vector<uint32_t>(w * h)}, gpu = cpu;
  auto render = [&](View &v, Canvas &c) {
    auto begin = std::chrono::steady_clock::now();
    v.draw(c, 0, 0, w, h, doc, int(start - objects.begin()));
    return std::chrono::duration<double, std::milli>(
               std::chrono::steady_clock::now() - begin)
        .count();
  };
  auto accelerated = view;
  for (bool useGpu : {false, true}) {
    Pass::setEnabled(useGpu);
    View &v = useGpu ? accelerated : view;
    Canvas &c = useGpu ? gpu : cpu;
    render(v, c);
    double ms = 0;
    for (int i = 1; i <= 6; ++i) {
      v.yaw = i * 11;
      ms += render(v, c);
    }
    std::cout << code << (useGpu ? " GPU " : " CPU ") << ms / 6 << " ms"
              << std::endl;
  }
  assert(!Pass::failed());
  for (bool top : {false, true}) {
    if (top) {
      view.top = accelerated.top = true;
      Pass::setEnabled(false);
      render(view, cpu);
      Pass::setEnabled(true);
      render(accelerated, gpu);
    }
    int ids = 0;
    double diff = 0;
    for (int i = 0; i < w * h; ++i) {
      if (view.pick(i % w, i / w) != accelerated.pick(i % w, i / w))
        ++ids;
      for (int shift : {0, 8, 16})
        diff += std::abs(int(cpu.pixels[i] >> shift & 255) -
                         int(gpu.pixels[i] >> shift & 255));
    }
    std::cout << code << (top ? " top " : " perspective ") << diff / (3 * w * h)
              << " mean channel difference, " << ids << " changed IDs"
              << std::endl;
    assert(diff / (3 * w * h) < 2 && ids < w * h / 100 && !Pass::failed());
  }
}
#endif
int main([[maybe_unused]] int argc, [[maybe_unused]] char **argv) {

  assert(SDL_Init(SDL_INIT_VIDEO));
  Pass::setEnabled(false);
  assert(!Pass::enabled());
  Pass::setEnabled(true);
  for (int w : {64, 66, 64, 100, 64}) {
    const int h = 64;
    Canvas out{w + 4, h + 4,
               std::vector<uint32_t>((w + 4) * (h + 4), 0x010101)};
    std::vector<int> ids(w * h, -1);
    std::vector<float> depth(w * h, 1e9f);
    std::vector<uint32_t> atlas(16384, 0x778899);
    for (int i = 0; i < 128; ++i)
      atlas[i * 128] = 0;
    Pass gpu(w, h, w == 100, 10, false, 10, 1, false, -1, nullptr, &atlas);
    assert(gpu.active());
    auto tri = [&](float d, int tile, int id, float u) {
      gpu.add({-4, -4, d, u, 0}, {4, -4, d, u, 0}, {0, 4, d, u, 0}, 0x123456,
              tile, 1, id, nullptr, 0, 0);
    };
    tri(6, 0, 23, .5);
    tri(7, -1, 52, 0);
    tri(5, 0, 24, 0);
    assert(gpu.finish(out, 2, 2, depth, ids));
    auto mid = w * h / 2 + w / 2;
    assert(ids[mid] == 23 && ids[0] == -1);
    assert(std::abs(depth[mid] - 6) < .001f);
    assert(out.pixels[(h / 2 + 2) * out.w + w / 2 + 2] == 0x778899);
    assert(out.pixels[0] == 0x010101);
    Pass water(w, h, false, 10, false, 10, 1, false, -1, nullptr, nullptr);
    assert(water.active());
    uint32_t patch[4] = {0x393933, 0x393933, 0x393933, 0x393933};
    float heights[4] = {2, 2, 2, 2};
    water.add({-2, -2, 8, 0, 0}, {2, -2, 8, 0, 0}, {0, 2, 8, 0, 0}, patch[0],
              -2, 1, -1, patch, 0, 0, heights);
    assert(water.finish(out, 2, 2, depth, ids));
    assert(ids[mid] == -1);
    assert(out.pixels[(h / 2 + 2) * out.w + w / 2 + 2] ==
           surface::water(patch[0], 2, 0, 0, 8));
    // The relief table follows the image tiles. Negative coordinates wrap.
    atlas.resize(16384 + 65536, 128);
    atlas.back() = 228;
    Pass detail(w, h, true, 10, false, 10, 1, false, -1, nullptr, &atlas, 1.f);
    assert(detail.active());
    detail.add({-2, -2, 8, 0, 0}, {2, -2, 8, 0, 0}, {0, 2, 8, 0, 0}, patch[0],
               -2, 1, -1, patch, -1, 1);
    assert(detail.finish(out, 2, 2, depth, ids));
    assert(out.pixels[(h / 2 + 2) * out.w + w / 2 + 2] ==
           surface::tint(patch[0], 0xfff5dc, .15f));
  }
#ifdef OPENBHD_ENGINE
  if (argc > 1)
    for (auto code : {"BH01", "TS03"})
      compare(argv[1], code);
#endif
  Pass::shutdown();
  SDL_Quit();
  std::cout << "Offscreen GPU texture, transparency, picking, depth and resize "
               "passed\n";
}
