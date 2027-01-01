#include "interface.hpp"
void Editor::newTexture(const std::string &file) {
  auto panel = std::make_unique<TexturePanel>();
  panel->create(fs::u8path(file));
  texture = std::move(panel);
}
void Editor::mediaOpened(const string &file, bool sound) {
  if (sound) {
    auto panel = std::make_unique<AudioPanel>();
    panel->open(fs::u8path(file));
    panel->setMission(path);
    audio = std::move(panel);
  } else {
    auto panel = std::make_unique<TexturePanel>();
    panel->open(fs::u8path(file));
    texture = std::move(panel);
  }
}
bool Editor::closeMedia() {
  if (audio)
    audio->stop();
  if ((audio && audio->dirty()) || (texture && texture->dirty())) {
    int choice = unsaved("Save your edits to a new file beside the original?");
    if (!choice)
      return false;
    if (choice == 2) {
      if (audio)
        audio->save();
      else
        texture->save();
    }
  }
  shutdown();
  return true;
}
