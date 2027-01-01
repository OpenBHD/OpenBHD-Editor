#include "interface.hpp"
#include <cstdlib>

void Editor::playtest() {
  if (base.empty() || path.empty() || game.empty()) {
    notice = "Open a campaign and save a mission copy before playtesting.";
    return;
  }
  if (dirty()) {
    notice = "Save your changes before playtesting.";
    return;
  }
  auto exe =
      fs::u8path(SDL_GetBasePath()).parent_path().parent_path().parent_path() /
      "OpenBHD" / "dist" / "native" / "BHD64";
#ifdef _WIN32
  exe += ".exe";
#endif
  if (auto location = SDL_getenv("OPENBHD_CLIENT"))
    exe = fs::u8path(location);
  if (!fs::is_regular_file(exe))
    throw std::runtime_error(
        "Set OPENBHD_CLIENT to the full path to the OpenBHD game executable.");
  auto client = fs::absolute(exe).u8string(),
       root = fs::absolute(game).u8string(),
       level = fs::absolute(path).u8string();
  const char *args[] = {client.c_str(), "--playtest", root.c_str(),
                        level.c_str(),  "--base",     base.c_str(),
                        "--start",      "1",          nullptr};
  auto props = SDL_CreateProperties();
  bool ok = props &&
            SDL_SetPointerProperty(props, SDL_PROP_PROCESS_CREATE_ARGS_POINTER,
                                   args) &&
            SDL_SetBooleanProperty(
                props, SDL_PROP_PROCESS_CREATE_BACKGROUND_BOOLEAN, true);
  auto process = ok ? SDL_CreateProcessWithProperties(props) : nullptr;
  SDL_DestroyProperties(props);
  if (!process)
    throw std::runtime_error(SDL_GetError());
  SDL_DestroyProcess(process);
  notice = "Playtest launched. Return to the client and press F6 after saving "
           "edits.";
}
