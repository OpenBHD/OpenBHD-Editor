#include "atomic.hpp"
#include "campaign.hpp"
#include "icons.hpp"
#include "interface.hpp"
#include "mod_project.hpp"
#include <cstring>
void Editor::loadCampaign(const fs::path &root, const string &code) {
  editor::Document next;
  View scene;
  if (!importCampaign(root, code, next, scene))
    throw std::runtime_error("Cannot open campaign mission");
  auto local = fs::absolute(root);
  auto catalog = std::make_unique<editor::Document>();
  catalog->loadBytes(next.bytes());
  navigation.load({}, local, code);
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
  navigation = {};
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
void Editor::startNew(const string &kind) {
  if (dirty())
    throw std::runtime_error("Save your current mission before starting a new one.");
  if (kind == "New mod" && !modding::available())
    throw std::runtime_error("Mod tools are unavailable in this build.");
  if (!templates || base.empty())
    return beginPicker(kind);
  newKind = kind == "New" ? "New mission" : kind;
  levelSite = true;
  newTitle.clear();
  creating = true;
}

namespace {
void checkTitle(const string &name) {
  if (name.find_first_not_of(" \t\r\n") == string::npos ||
      name.find_first_of("\r\n\t") != string::npos)
    throw std::runtime_error("Enter a single-line mission title.");
}

// Prefer a dry start when a deleted helicopter or boat was over water.
void placeStart(editor::Document &mission, View &terrain, bool flatten) {
  const auto player = mission.objects().at(0);
  double x = player.x, y = player.y;
  if (!flatten && terrain.ground(x, y) <= terrain.water) {
    bool found = false;
    for (int radius = 2; radius <= 1024 && !found; radius += 2) {
      for (int i = 0; i < 32; ++i) {
        double angle = i * 3.141592653589793 / 16;
        double u = x + radius * std::cos(angle), v = y + radius * std::sin(angle);
        if (terrain.ground(u, v) > terrain.water + .5) {
          x = u;
          y = v;
          found = true;
          break;
        }
      }
    }
    if (!found)
      throw std::runtime_error("No dry ground near this start. Choose a level map.");
  }
  if (flatten) {
    Paint brush;
    brush.open(terrain);
    brush.mode = Paint::Flatten;
    brush.height = std::max(terrain.water + 1, terrain.ground(x, y));
    brush.square = true;
    brush.radius = 60;
    brush.hardness = 80;
    brush.strength = 1;
    brush.dab(terrain, x, y);
  }
  mission.edit(0, x, y, terrain.ground(x, y), player.heading);
}
} // namespace

void Editor::finishNew(const string &filename) {
  if (!creating || !templates || base.empty() || dirty())
    throw std::runtime_error("Reopen the new project dialog.");
  checkTitle(newTitle);
  auto file = fs::absolute(fs::u8path(filename));
  if (!file.has_extension())
    file += ".bms";
  auto ext = file.extension().u8string();
  for (char &ch : ext)
    if (ch >= 'A' && ch <= 'Z')
      ch += 'a' - 'A';
  if (ext != ".bms")
    throw std::runtime_error("Choose a .bms filename.");
  if (fs::equivalent(file.parent_path(), game))
    throw std::runtime_error("Choose a project folder outside the game folder.");
  auto meta = file;
  meta += ".base";
  for (auto suffix : {".bms", ".BMS", ".wac", ".WAC", ".scene", ".land", ".compounds",
                      ".cine", ".ain", ".AIN", ".mod.json"})
    if (fs::exists(fs::symlink_status(fs::path(file).replace_extension(suffix))))
      throw std::runtime_error("A project with that name exists. Choose a new name.");
  if (fs::exists(fs::symlink_status(file)) || fs::exists(fs::symlink_status(meta)))
    throw std::runtime_error("Choose a new project name.");

  // Prepare a clean scene before touching the active document. A cancelled
  // save or a full disk leaves the original mission and its undo stack intact.
  View scene;
  editor::Document original;
  importCampaign(game, base, original, scene);
  auto fresh = original.blank(newTitle);
  const bool map = newKind == "New map", mod = newKind == "New mod";
  placeStart(fresh, scene, map && levelSite);
  // Grounding the initial spawn is part of creation, not a user edit.
  fresh.loadBytes(fresh.bytes());
  SaveBatch batch;
  batch.add(meta, base);
  scene.saveLand(file, &batch);
  fresh.save(file, &batch);
  auto assets = file.parent_path() / "assets";
  bool madeAssets = false;
  if (mod) {
    batch.add(fs::path(file).replace_extension(".mod.json"), modding::encode({}));
    if (!fs::exists(fs::symlink_status(assets)))
      madeAssets = fs::create_directory(assets);
    if (!fs::is_directory(fs::symlink_status(assets)))
      throw std::runtime_error(
          "Choose a project folder with a regular assets directory.");
  }
  try {
    batch.commit();
  } catch (...) {
    if (madeAssets)
      storage::discard(assets);
    throw;
  }
  const Workspace layout(*this);
  doc = std::move(fresh);
  *templates = std::move(original);
  view = std::move(scene);
  layout.apply(*this);
  navigation = {};
  compounds = {};
  cinema = {};
  path = file;
  hasScene = true;
  source = path.filename().u8string();
  reset();
  title();
  notice = "Created " + source;
  if (map)
    paint.open(view);
  if (mod)
    modManager.open(*this);
}

void Editor::drawNew() {
  const bool map = newKind == "New map", mod = newKind == "New mod";
  int x = (width - 456) / 2, y = (height - 208) / 2;
  hits.clear();
  rect(x, y, 456, 208, p.panel);
  frame(x, y, 456, 208, false);
  rect(x + 4, y + 4, 448, 25, p.active);
  drawIcon(*c,
           mod   ? "Mod manager"
           : map ? "Terrain brush"
                 : "New",
           x + 10, y + 8, p.accent);
  label(x + 34, y + 8, newKind, p.accent, true);
  button(x + 426, y + 5, 24, 23, "", "Close");
  hits.back().click = [this] { creating = false; };
  label(x + 15, y + 41, base + " terrain with one player start", p.text);
  if (!atlas.visible()) {
    button(x + 287, y + 34, 151, 26, "Change terrain", "Campaign");
    hits.back().click = [this] {
      creating = false;
      beginPicker(newKind);
    };
  }
  label(x + 15, y + 72, "Title", p.text);
  rect(x + 70, y + 66, 368, 28, p.field);
  frame(x + 70, y + 66, 368, 28, true);
  label(x + 77, y + 72, newTitle + "_", p.text, false, 352);
  if (map) {
    button(x + 15, y + 102, 208, 26, "Level 96 m around spawn", "Level", levelSite);
    hits.back().click = [this] { levelSite = true; };
    button(x + 230, y + 102, 208, 26, "Keep original ground", "Keep", !levelSite);
    hits.back().click = [this] { levelSite = false; };
  } else {
    label(x + 15, y + 108,
          mod ? "Adds an assets folder and a mod manifest."
              : "No buildings, enemies or events.",
          p.muted);
  }
  label(x + 15, y + 137,
        atlas.visible() ? "Use Save as when ready."
                        : "Choose a new BMS filename in your project folder.",
        p.muted);
  button(x + 218, y + 165, 112, 29, atlas.visible() ? "Create" : "Save as...",
         "Save as", true);
  hits.back().click = [this] {
    SDL_Event key{};
    key.type = SDL_EVENT_KEY_DOWN;
    key.key.key = SDLK_RETURN;
    newEvent(key);
  };
  button(x + 338, y + 165, 100, 29, "Cancel", "Cancel");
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
      checkTitle(newTitle);
      if (atlas.visible()) {
        blank(newTitle);
        creating = false;
        title();
      } else {
        templates->blank(newTitle);
        requestProject();
      }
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
