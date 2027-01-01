#include "campaign.hpp"
#include "icons.hpp"
#include "interface.hpp"
#include <cstring>
void Editor::loadCampaign(const fs::path &root, const string &code) {
  editor::Document next;
  View scene;
  if (!importCampaign(root, code, next, scene))
    throw std::runtime_error("Cannot open campaign mission");
  auto local = fs::absolute(root);
  auto catalog = std::make_unique<editor::Document>();
  catalog->loadBytes(next.bytes());
  navigation.load({},local,code);
  doc = std::move(next);
  const Workspace layout(*this);
  view = std::move(scene);
  layout.apply(*this);
  templates = std::move(catalog);
  compounds = {};
  cinema = {};
  hasScene = true;
  game = std::move(local);
  source = base = code;
  path.clear();
  reset();
}
void Editor::ensureScript() {
  if (script.loaded())
    return;
  if (path.empty())
    script.loadText(campaignScript(game, base));
  else {
    auto file = path;
    file.replace_extension(".wac");
    script.open(file);
  }
}
void Editor::blank(const string &name) {
  if (dirty())
    throw std::runtime_error("Save your current mission first.");
  if (!templates || base.empty())
    throw std::runtime_error("Open a campaign map first.");
  if (name.find_first_not_of(" \t\r\n") == string::npos ||
      name.find_first_of("\r\n\t") != string::npos)
    throw std::runtime_error("Enter a single-line mission title.");
  auto fresh = templates->blank(name);
  // Reload the base scene so an already saved terrain overlay does not
  // silently become part of the new project.
  if (!path.empty())
    loadCampaign(game, base);
  navigation={};
  doc = std::move(fresh);
  compounds = {};
  cinema = {};
  source = name;
  path.clear();
  reset();
  script.loadText("");
}
void Editor::setStarts(int count, double spacing) {
  group = doc.setStarts(count, spacing);
  sel = int(group.at(0));
  focus();
  list = false;
  placing = -1;
  notice = to_string(group.size()) + " player starts";
  title();
}
void Editor::drawNew() {
  int x = (width - 422) / 2, y = (height - 184) / 2;
  hits.clear();
  rect(x, y, 422, 184, p.panel);
  frame(x, y, 422, 184, false);
  rect(x + 4, y + 4, 414, 25, p.active);
  drawIcon(*c, "New", x + 10, y + 8, p.accent);
  label(x + 34, y + 8, "New mission", p.accent, true);
  button(x + 392, y + 5, 24, 23, "", "Close");
  hits.back().click = [this] { creating = false; };
  label(x + 15, y + 41, "Use " + base + " terrain and one player start.", p.text);
  label(x + 15, y + 72, "Title", p.text);
  rect(x + 70, y + 66, 336, 28, p.field);
  frame(x + 70, y + 66, 336, 28, true);
  label(x + 77, y + 72, newTitle + "_", p.text, false, 322);
  label(x + 15, y + 104, "The new mission starts without events or a script.", p.muted);
  button(x + 198, y + 139, 100, 29, "Create", "Create", true);
  hits.back().click = [this] {
    blank(newTitle);
    creating = false;
    title();
  };
  button(x + 305, y + 139, 100, 29, "Cancel", "Cancel");
  hits.back().click = [this] { creating = false; };
}
void Editor::newEvent(const SDL_Event &e) {
  if (e.type == SDL_EVENT_TEXT_INPUT &&
      newTitle.size() + std::strlen(e.text.text) <= 62)
    newTitle += e.text.text;
  if (e.type == SDL_EVENT_KEY_DOWN) {
    if (e.key.key == SDLK_ESCAPE)
      creating = false;
    if (e.key.key == SDLK_RETURN) {
      blank(newTitle);
      creating = false;
      title();
    }
    if (e.key.key == SDLK_BACKSPACE && !newTitle.empty()) {
      auto n = newTitle.size() - 1;
      while (n && (newTitle[n] & 192) == 128)
        --n;
      newTitle.resize(n);
    }
  }
  if (e.type == SDL_EVENT_MOUSE_BUTTON_DOWN && e.button.button == SDL_BUTTON_LEFT) {
    SDL_Point pos{int(e.button.x), int(e.button.y)};
    for (auto &hit : hits)
      if (SDL_PointInRect(&pos, &hit.box)) {
        hit.click();
        break;
      }
  }
}
