#include "campaign.hpp"
#include "interface.hpp"
#include <iostream>
#ifdef _WIN32
#include <SDL3/SDL_main.h>
#endif
int main(int argc, char **argv) {
  try {
    Editor app;
    if (char *dir = SDL_GetPrefPath("OpenBHD", "Editor")) {
      app.prefs = fs::u8path(dir) / "appearance.txt";
      SDL_free(dir);
      int n;
      if (std::ifstream(app.prefs) >> n && n >= 0 && n <= 6)
        app.theme = n;
    }
    app.savedPalette = app.appearance.load(app.theme, app.prefs);
    if (argc == 3) {
      app.hasScene =
          importCampaign(fs::u8path(argv[1]), argv[2], app.doc, app.view);
      app.game = fs::absolute(fs::u8path(argv[1]));
      app.source = app.base = argv[2];
      app.reset();
    } else if (argc == 2)
      app.opened(argv[1]);
    else if (argc > 3)
      throw std::runtime_error(
          "Usage: OpenBHD-Editor [MISSION.bms | GAME CODE]");
    return run(app, "OpenBHD Mission Editor");
  } catch (const std::exception &e) {
    std::cerr << e.what() << '\n';
    showError(e.what());
    return 1;
  }
}
