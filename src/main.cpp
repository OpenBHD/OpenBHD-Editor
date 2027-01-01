#include "campaign.hpp"
#include "interface.hpp"
#include "mcp.hpp"
#include <iostream>
#ifdef _WIN32
#include <SDL3/SDL_main.h>
#endif
int main(int argc, char **argv) {
  try {
    if (argc > 1 && std::string(argv[1]) == "--mcp-edit") {
      if (argc != 5 || !*argv[4]) {
        std::cerr << "Usage: OpenBHD-Editor --mcp-edit GAME CODE FOLDER\n";
        return 2;
      }
      return runMcp(fs::u8path(argv[2]), argv[3], fs::u8path(argv[4]));
    }
    if (argc > 1 && std::string(argv[1]) == "--mcp") {
      if (argc != 4) {
        std::cerr << "Usage: OpenBHD-Editor --mcp GAME CODE\n";
        return 2;
      }
      return runMcp(fs::u8path(argv[2]), argv[3]);
    }
    Editor app;
    if (char *dir = SDL_GetPrefPath("OpenBHD", "Editor")) {
      app.prefs = fs::u8path(dir) / "appearance.txt";
      SDL_free(dir);
      int n;
      if (std::ifstream(app.prefs) >> n && n >= 0 && n <= 6)
        app.theme = n;
    }
    app.readLayout();
    if (argc < 3 && !app.prefs.empty()) {
      std::ifstream input(app.prefs.parent_path() / "campaign-root.txt",
                          std::ios::binary);
      std::string dir;
      if (input && std::getline(input, dir) && dir.size() < 32768) {
        auto path = fs::u8path(dir);
        std::error_code ec;
        if (path.is_absolute() && fs::is_directory(path, ec))
          app.game = path;
      }
    }
    app.bindings.load(app.prefs);
    app.learn.start(app.prefs, argc == 1);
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
