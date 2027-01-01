#include "../src/interface.hpp"
#include <cassert>
#include <iostream>
#include <random>
int main() {
  assert(SDL_Init(SDL_INIT_VIDEO));
  auto dir =
      fs::temp_directory_path() / ("bookmarks-" + to_string(std::random_device{}()));
  assert(fs::create_directory(dir));
  {
    Editor app;
    app.prefs = dir / "appearance.txt";
    auto file = dir / "cameras.txt";
    std::vector<unsigned char> b(616 + 176 + 20096 + 16);
    std::copy_n("BMS\x11", 4, b.begin());
    b[168] = 1;
    app.doc.loadBytes(b);
    for (int i = 0; i < 12; ++i) {
      app.base = "BH" + to_string(100 + i).substr(1);
      app.reset();
      app.view.focus(i + 0.125, i + 1, i + 2);
      app.view.top = true;
      app.action("Save position 1");
      assert(app.camera.saved(1));
    }
    app.base = "BH01";
    app.reset();
    assert(!app.camera.saved(1));
    app.base = "BH02";
    app.reset();
    assert(app.camera.saved(1));
    app.view.split = true;
    app.view.top = false;
    app.action("Recall position 1");
    assert(app.view.split && app.view.top && app.view.x == 2.125);
    app.view.x = 90;
    app.action("Save position 1");
    app.action("Save position 2");
    app.reset();
    app.view.x = 0;
    app.action("Recall position 1");
    assert(app.camera.saved(2) && app.view.x == 90);
    app.base = "TS02";
    app.reset();
    assert(!app.camera.saved(1));
    app.action("Recall position 3");
    assert(!app.notice.empty());
    app.liveMcp = true;
    app.base = "BH02";
    app.reset();
    assert(!app.camera.saved(2));
    app.liveMcp = false;
    std::ofstream(file) << "BH01 3 2 3 4 5 6 999999 0\n";
    auto size = fs::file_size(file);
    app.reset();
    assert(!app.camera.saved(1));
    app.action("Save position 1");
    assert(fs::file_size(file) == size &&
           app.notice.find("session only") != string::npos);
    fs::remove(file);
  }
  fs::remove(dir);
  SDL_Quit();
  std::cout << "Camera position history, campaign isolation and invalid input passed\n";
}
