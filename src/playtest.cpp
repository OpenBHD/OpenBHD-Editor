#include "interface.hpp"
#include <cstdlib>
#include <cstring>
#include "atomic.hpp"
#include "mod_project.hpp"

namespace {
// Compare in chunks so a repeated F5 neither rewrites a clean file nor
// allocates a second copy of a potentially large texture set.
bool matches(const fs::path &file, const modding::Bytes &bytes) {
  if (fs::file_size(file) != bytes.size())
    return false;
  std::ifstream stream(file, std::ios::binary);
  char chunk[16384];
  for (size_t pos = 0; pos < bytes.size();) {
    size_t n = std::min(bytes.size() - pos, sizeof chunk);
    if (!stream.read(chunk, n) || std::memcmp(chunk, bytes.data() + pos, n))
      return false;
    pos += n;
  }
  return bool(stream);
}
bool compileProject(const fs::path &mission) {
  auto manifest = fs::path(mission).replace_extension(".mod.json");
  if (!fs::exists(fs::symlink_status(manifest)))
    return true;
  auto result = modding::compile(mission, modding::load(mission));
  auto target = fs::path(mission).replace_extension(".models");
  auto status = fs::symlink_status(target);
  if (!fs::exists(status)) {
    if (result.models.empty())
      return true;
  } else {
    if (!fs::is_regular_file(status))
      throw std::runtime_error("Choose a regular model sidecar");
    if (matches(target, result.models))
      return true;
    const SDL_MessageBoxButtonData choices[] = {
        {SDL_MESSAGEBOX_BUTTON_ESCAPEKEY_DEFAULT, 0, "Cancel"},
        {0, 1, result.models.empty() ? "Clear replacements" : "Replace"}};
    SDL_MessageBoxData info{
        SDL_MESSAGEBOX_WARNING,
        nullptr,
        "Playtest models",
        "This playtest will replace the existing .models file beside the mission. Keep "
        "a copy of any manual edits first.",
        2,
        choices,
        nullptr};
    int choice = 0;
    if (!SDL_ShowMessageBox(&info, &choice) || choice != 1)
      return false;
  }
  writeAtomic(target, result.models);
  return true;
}
} // namespace

void Editor::playtest() {
  if (base.empty() || path.empty() || game.empty()) {
    notice = "Open a campaign and save a mission copy before playtesting.";
    return;
  }
  if (dirty()) {
    notice = "Save your changes before playtesting.";
    return;
  }
  auto exe = fs::u8path(SDL_GetBasePath()).parent_path().parent_path().parent_path() /
             "OpenBHD" / "dist" / "native" / "BHD64";
#ifdef _WIN32
  exe += ".exe";
#endif
  if (auto location = SDL_getenv("OPENBHD_CLIENT"))
    exe = fs::u8path(location);
  if (!fs::is_regular_file(exe))
    throw std::runtime_error(
        "Set OPENBHD_CLIENT to the full path to the OpenBHD game executable.");
  if (!compileProject(path)) {
    notice = "Playtest cancelled.";
    return;
  }
  auto client = fs::absolute(exe).u8string(), root = fs::absolute(game).u8string(),
       level = fs::absolute(path).u8string();
  const char *args[] = {client.c_str(), "--playtest", root.c_str(),
                        level.c_str(),  "--base",     base.c_str(),
                        "--start",      "1",          nullptr};
  auto props = SDL_CreateProperties();
  bool ok =
      props &&
      SDL_SetPointerProperty(props, SDL_PROP_PROCESS_CREATE_ARGS_POINTER, args) &&
      SDL_SetBooleanProperty(props, SDL_PROP_PROCESS_CREATE_BACKGROUND_BOOLEAN, true);
  auto process = ok ? SDL_CreateProcessWithProperties(props) : nullptr;
  SDL_DestroyProperties(props);
  if (!process)
    throw std::runtime_error(SDL_GetError());
  SDL_DestroyProcess(process);
  notice = "Playtest launched. Return to the client and press F6 after saving "
           "edits.";
}
