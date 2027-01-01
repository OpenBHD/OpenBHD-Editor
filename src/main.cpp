#include "desktop.hpp"
#include "campaign.hpp"
#include "interface.hpp"
#include "mcp.hpp"
#include <iostream>
#ifdef _WIN32
#include <SDL3/SDL_main.h>
#endif
int main(int argc, char **argv) {
  try {
    if (argc == 2 && std::string(argv[1]) == "--version") {
      std::cout << "OpenBHD Editor 0.2.0\n";
      return 0;
    }
    if (argc > 1 && (std::string(argv[1]) == "--mcp-edit" ||
                     std::string(argv[1]) == "--mcp-live")) {
      if (argc != 5 || !*argv[4]) {
        std::cerr
            << "Usage: OpenBHD-Editor [--mcp-edit | --mcp-live] GAME CODE FOLDER\n";
        return 2;
      }
      return runMcp(fs::u8path(argv[2]), argv[3], fs::u8path(argv[4]),
                    std::string(argv[1]) == "--mcp-live");
    }
    if (argc > 1 && std::string(argv[1]) == "--mcp") {
      if (argc != 4) {
        std::cerr << "Usage: OpenBHD-Editor --mcp GAME CODE\n";
        return 2;
      }
      return runMcp(fs::u8path(argv[2]), argv[3]);
    }
    desktop::monitor();
    Editor app;
    app.loadSettings(argc == 1);
    if (argc == 3) {
      app.loadCampaign(fs::u8path(argv[1]), argv[2]);
    } else if (argc == 2)
      app.opened(argv[1]);
    else if (argc > 3)
      throw std::runtime_error("Usage: OpenBHD-Editor [MISSION.bms | GAME [CODE]]");
    return run(app, "OpenBHD Mission Editor");
  } catch (const std::exception &e) {
    std::cerr << e.what() << '\n';
    showError(e.what());
    return 1;
  }
}
