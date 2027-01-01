#include <sstream>
#include "mod_manager.hpp"
#include "catalogue.hpp"
#include "icons.hpp"
#include "interface.hpp"
#include "mod_project.hpp"

namespace {
constexpr int width = 736, height = 584;
enum Action {
  Close,
  Version,
  Enable,
  Dependency,
  Target,
  Model,
  Texture,
  Option,
  Add,
  Up,
  Down,
  Drop,
  Choose,
  Bind,
  Remove,
  Rule,
  Refresh,
  Folder,
  Check,
  Play,
  Package,
  Save
};
struct Button {
  SDL_Rect rect;
  Action action;
  int index;
};
struct Choice {
  int selected = 0;
  std::vector<string> options;
};
int page(int i, int top, int count, int size) {
  return std::clamp(top, std::max(0, i - size + 1),
                    std::max(0, std::min(i, count - size)));
}
void showFiles(const fs::path &path) {
  string dir = fs::canonical(path.parent_path()).generic_u8string();
  if (dir.empty() || dir.rfind("//", 0) == 0)
    throw std::runtime_error("Choose a local project folder.");
  string uri = "file://";
#ifdef _WIN32
  uri += '/';
#endif
  static constexpr char digits[] = "0123456789ABCDEF";
  for (unsigned char c : dir) {
    if ((c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') ||
        c == '-' || c == '_' || c == '.' || c == '/' || c == ':')
      uri += c;
    else {
      uri += '%';
      uri += digits[c >> 4];
      uri += digits[c & 15];
    }
  }
  if (!SDL_OpenURL(uri.c_str()))
    throw std::runtime_error("Open the project folder in your file manager.");
}
} // namespace
struct ModManager::State {
  fs::path file;
  modding::Config config;
  std::vector<modding::Dependency> sources;
  std::map<int, string> names;
  std::set<int> used;
  std::vector<int> types;
  std::vector<string> models, textures;
  std::map<Action, Choice> choices;
  std::vector<Button> buttons;
  int x = 0, y = 0, dep = -1, rule = -1, depTop = 0, ruleTop = 0, optionTop = 0;
  Action popup = Close;
  bool changed = false, typing = false, replace = false;
  string status = "Dependencies load in order. Local replacements load last.";
  int statusTop = 0;
  string lastStatus;
  int target() const {
    return types.empty() ? 0 : types.at(choices.at(Target).selected);
  }
  void modified() {
    changed = true;
    status = "Changes pending. Check the load order before playtesting.";
  }
  void selectTarget(int type) {
    auto it = std::find(types.begin(), types.end(), type);
    choices[Target].selected = it == types.end() ? 0 : int(it - types.begin());
    rule = -1;
    for (int i = 0; i < int(config.overrides.size()); ++i)
      if (config.overrides[i].type == target())
        rule = i;
    auto set = [&](Action id, const std::vector<string> &files, const string &value) {
      auto &c = choices[id];
      c.options = {id == Model ? "Original mesh" : "Model textures"};
      c.options.insert(c.options.end(), files.begin(), files.end());
      c.selected = 0;
      if (!value.empty()) {
        auto at = std::find(files.begin(), files.end(), value);
        c.selected = 1 + int(at - files.begin());
        if (at == files.end())
          c.options.push_back("Missing: " + value);
      }
    };
    set(Model, models, rule < 0 ? "" : config.overrides[rule].model);
    set(Texture, textures, rule < 0 ? "" : config.overrides[rule].texture);
    ruleTop = page(rule, ruleTop, int(config.overrides.size()), 5);
  }
  void refresh(int type) {
    auto available = modding::dependencies(file);
    auto files = modding::assets(file);
    models.clear();
    textures.clear();
    for (const auto &name : files) {
      auto ext = fs::u8path(name).extension().u8string();
      for (auto &c : ext)
        if (c >= 'A' && c <= 'Z')
          c += 32;
      if (ext == ".glb")
        models.push_back(name);
      if (ext == ".png")
        textures.push_back(name);
    }
    sources = std::move(available);
    choices[Dependency] = {};
    for (auto &s : sources)
      choices[Dependency].options.push_back(s.name + "    " + s.version);
    selectTarget(type);
  }
  void initialize(Editor &app) {
    file = fs::absolute(app.path);
    config = modding::load(file);
    dep = config.dependencies.empty() ? -1 : 0;
#ifdef OPENBHD_ENGINE
    static const std::map<int, const char *> catalog = {
#include "items.inc"
    };
#endif
    for (const auto &o : app.doc.objects())
      if (o.type > 0 && o.partition != 2
#ifdef OPENBHD_ENGINE
          && catalog.count(o.type)
#endif
          && used.insert(o.type).second)
        names[o.type] = editor::modelName(o);
#ifdef OPENBHD_ENGINE
    // A fresh project only contains a spawn marker. Offer the terrain's
    // library without reporting those types as already placed.
    for (const auto &o : app.librarySource().objects())
      if (o.type > 0 && o.partition != 2 && catalog.count(o.type))
        names.emplace(o.type, editor::modelName(o));
#endif
    for (auto &b : config.overrides)
      names.emplace(b.type, "Unused");
    for (auto &[id, label] : names)
      types.push_back(id);
    std::stable_sort(types.begin(), types.end(),
                     [this](int a, int b) { return names.at(a) < names.at(b); });
    for (int id : types)
      choices[Target].options.push_back(names.at(id) + "   (" + to_string(id) + ")");
    int current = app.selected() ? app.object().type : 0;
    if (!names.count(current) && !config.overrides.empty())
      current = config.overrides.front().type;
    refresh(current);
  }
  void save() {
    modding::save(file, config);
    changed = false;
    status = "Saved project settings.";
  }
  void check() {
    auto result = modding::compile(file, config, used);
    status = result.enabled ? "Load order" : "Disabled";
    for (auto &item : result.order)
      status += "    " + item.name + " " + item.version;
    status += "\n" + to_string(result.owners.size()) + " active types     " +
              to_string((result.models.size() + 1023) / 1024) + " KB compiled";
    for (auto &note : result.notes)
      status += "\n" + note;
  }
  void perform(Action id, int index, Editor &app) {
    auto &deps = config.dependencies;
    auto &rules = config.overrides;
    typing = false;
    if (id == Option) {
      if (popup == Close)
        return;
      auto current = popup;
      popup = Close;
      choices[current].selected = index;
      if (current == Target)
        selectTarget(target());
      return;
    }
    if (popup != Close) {
      popup = Close;
      return;
    }
    if (id >= Dependency && id <= Texture) {
      popup = id;
      optionTop = std::max(0, choices[id].selected - 3);
      return;
    }
    switch (id) {
    case Close:
      if (changed) {
        int answer = unsaved("Save the mod project before closing?");
        if (!answer)
          return;
        if (answer == 2)
          save();
      }
      app.modManager.close();
      return;
    case Version:
      typing = replace = true;
      return;
    case Enable:
      config.enabled = !config.enabled;
      break;
    case Choose:
      dep = index;
      return;
    case Add: {
      auto &d = sources.at(choices[Dependency].selected);
      for (auto &entry : deps)
        if (entry.name == d.name)
          throw std::runtime_error("Already in the load order.");
      deps.push_back(d);
      dep = int(deps.size()) - 1;
      break;
    }
    case Up:
    case Down: {
      int other = dep + (id == Up ? -1 : 1);
      std::swap(deps.at(dep), deps.at(other));
      dep = other;
      break;
    }
    case Drop:
      if (dep < 0 || dep >= int(deps.size()))
        return;
      deps.erase(deps.begin() + dep);
      dep = std::min(dep, int(deps.size()) - 1);
      break;
    case Rule:
      selectTarget(rules.at(index).type);
      return;
    case Remove:
      if (rule < 0 || rule >= int(rules.size()))
        return;
      rules.erase(rules.begin() + rule);
      selectTarget(target());
      break;
    case Bind: {
      auto value = [&](Action field, const std::vector<string> &files) {
        int i = choices[field].selected;
        if (i > int(files.size()))
          throw std::runtime_error("Choose a replacement for the missing file.");
        return i ? files[i - 1] : string{};
      };
      modding::Binding entry{target(), value(Model, models), value(Texture, textures)};
      if (entry.model.empty() && entry.texture.empty())
        throw std::runtime_error("Choose a GLB model or PNG texture first.");
      if (rule < 0)
        rules.push_back(entry);
      else
        rules.at(rule) = entry;
      selectTarget(entry.type);
      break;
    }
    case Refresh:
      refresh(target());
      status = to_string(models.size()) + " models and " + to_string(textures.size()) +
               " textures found.";
      return;
    case Folder:
      showFiles(file);
      status = "Add GLB or PNG files beside your mission, then click Refresh.";
      return;
    case Check:
      check();
      return;
    case Save:
      save();
      return;
    case Package: {
      if (changed || app.dirty())
        throw std::runtime_error("Save the project before exporting.");
      auto output = modding::package(file, app.base, used);
      status = "Exported " + output.u8string();
      return;
    }
    case Play:
      if (changed)
        throw std::runtime_error("Save project settings before playtesting.");
      app.playtest();
      status = app.notice;
      return;
    default:
      return;
    }
    depTop = page(dep, depTop, int(deps.size()), 3);
    modified();
  }
};

void ModManager::open(Editor &app) {
  if (!modding::available())
    throw std::runtime_error("Mod tools are unavailable in this build.");
  if (app.path.empty() || app.dirty() ||
      !fs::is_regular_file(fs::symlink_status(app.path)))
    throw std::runtime_error("Save a mission copy before opening Mod manager.");
  auto next = std::make_shared<State>();
  next->initialize(app);
  state = std::move(next);
}
bool ModManager::dirty() const { return state && state->changed; }
void ModManager::save() {
  if (state)
    state->save();
}

void ModManager::draw(Editor &a) {
  auto &s = *state;
  auto &c = *a.c;
  auto &p = a.p;
  auto &cfg = s.config;
  a.hits.clear();
  s.buttons.clear();
  int x = s.x = (c.w - width) / 2, y = s.y = (c.h - height) / 2;
  auto box = [&](int l, int t, int w, int h, uint32_t fill, bool inset = true) {
    a.rect(x + l, y + t, w, h, fill);
    a.frame(x + l, y + t, w, h, inset);
  };
  auto label = [&](int l, int t, string text, int w, bool bold = false) {
    a.label(x + l, y + t, text, p.text, bold, w);
  };
  auto hit = [&](int l, int t, int w, int h, Action id, int i = 0) {
    s.buttons.push_back({{l, t, w, h}, id, i});
  };
  auto button = [&](int l, int t, int w, string title, Action id, bool enabled = true) {
    box(l, t, w, 26, p.panel, false);
    if (id == Close)
      drawIcon(c, "Close", x + l + 5, y + t + 5, p.text);
    else
      a.label(x + l + (w - c.width(title)) / 2, y + t + 5, title,
              enabled ? p.text : p.muted);
    if (enabled)
      hit(l, t, w, 26, id);
  };
  auto section = [&](int t, int h, string title) {
    a.frame(x + 14, y + t, width - 28, h, true);
    a.rect(x + 25, y + t - 8, c.width(title, true) + 12, 17, p.panel);
    label(31, t - 8, title, width - 64, true);
  };
  SDL_Rect drop{};
  auto combo = [&](int l, int t, int w, Action id) {
    auto &pick = s.choices[id];
    box(l, t, w, 26, p.field);
    bool ok = !pick.options.empty();
    label(l + 7, t + 5,
          ok                 ? pick.options.at(pick.selected)
          : id == Dependency ? "No other saved projects"
                             : "No replaceable objects",
          w - 38);
    box(l + w - 25, t + 2, 23, 22, p.panel, false);
    drawIcon(c, "Drop down", x + l + w - 22, y + t + 5, ok ? p.text : p.muted);
    if (ok)
      hit(l, t, w, 26, id);
    if (s.popup == id)
      drop = {l, t, w, 26};
  };
  auto row = [&](int l, int t, int w, bool selected, Action id, int i) {
    if (selected)
      a.rect(x + l, y + t, w, 20, p.active);
    hit(l, t, w, 20, id, i);
  };
  box(0, 0, width, height, p.panel, false);
  a.rect(x + 4, y + 4, width - 8, 28, p.active);
  drawIcon(c, "Mod manager", x + 11, y + 10, p.accent);
  label(35, 10, "Mod manager", 236, true);
  button(width - 31, 5, 26, "", Close);
  label(17, 45, s.file.stem().u8string() + (s.changed ? " *" : ""), 330, true);
  label(375, 45, "Version", 67);
  box(440, 40, 132, 26, s.typing ? p.active : p.field);
  label(446, 45, cfg.version + (s.typing ? "_" : ""), 120);
  hit(440, 40, 132, 26, Version);
  box(602, 45, 16, 16, p.field);
  if (cfg.enabled)
    drawIcon(c, "Checked", x + 602, y + 45, p.accent);
  label(626, 45, "Enabled", 88);
  hit(600, 40, 108, 26, Enable);
  section(83, 122, "Dependencies in load order");
  combo(26, 99, 356, Dependency);
  button(389, 99, 67, "Add", Add, !s.sources.empty());
  int n = int(cfg.dependencies.size());
  button(463, 99, 64, "Up", Up, s.dep > 0);
  button(534, 99, 70, "Down", Down, s.dep >= 0 && s.dep + 1 < n);
  button(611, 99, 99, "Remove", Drop, s.dep >= 0);
  box(26, 131, 684, 65, p.field);
  if (!n)
    a.label(x + 35, y + 140, "No dependencies", p.muted);
  for (int i = s.depTop; i < std::min(s.depTop + 3, n); ++i) {
    int t = 134 + (i - s.depTop) * 20;
    row(29, t, 678, i == s.dep, Choose, i);
    label(36, t + 2, to_string(i + 1) + ".    " + cfg.dependencies[i].name, 500);
    label(580, t + 2, cfg.dependencies[i].version, 120);
  }
  section(223, 241, "Local replacements");
  label(27, 245, "Object", 65);
  combo(92, 240, 368, Target);
  button(468, 240, 138, "Project files...", Folder);
  button(613, 240, 97, "Refresh", Refresh);
  label(27, 277, "Model", 63);
  combo(92, 272, 201, Model);
  label(306, 277, "Texture", 64);
  combo(370, 272, 182, Texture);
  button(559, 272, 58, "Set", Bind, s.target() != 0);
  button(624, 272, 86, "Remove", Remove, s.rule >= 0);
  box(26, 305, 684, 106, p.field);
  if (cfg.overrides.empty())
    a.label(x + 35, y + 315, "No local replacements", p.muted);
  for (int i = s.ruleTop; i < std::min(s.ruleTop + 5, int(cfg.overrides.size())); ++i) {
    auto &r = cfg.overrides[i];
    int t = 308 + (i - s.ruleTop) * 20;
    row(29, t, 678, i == s.rule, Rule, i);
    label(36, t + 2, to_string(r.type) + "   " + s.names.at(r.type), 222);
    label(267, t + 2, r.model.empty() ? "Original mesh" : r.model, 205);
    label(481, t + 2, r.texture.empty() ? "Model textures" : r.texture, 220);
  }
  label(28, 417,
        "Replacements apply to every instance in OpenBHD. Collision geometry stays "
        "unchanged.",
        674);
  a.label(x + 28, y + 436,
          "Place GLB and PNG files beside the mission or in its assets folder. Click "
          "Refresh to rescan.",
          p.muted);
  box(14, 474, 708, 61, p.field);
  std::istringstream lines(s.status);
  string line;
  if (s.lastStatus != s.status) {
    s.lastStatus = s.status;
    s.statusTop = 0;
  }
  std::vector<string> notes;
  while (std::getline(lines, line)) {
    while (c.width(line) > 658) {
      size_t n = std::min<size_t>(80, line.size());
      while (n && n < line.size() && (line[n] & 0xc0) == 0x80)
        --n;
      if (!n)
        break;
      notes.push_back(line.substr(0, n));
      line.erase(0, n);
    }
    notes.push_back(line);
  }
  s.statusTop = std::clamp(s.statusTop, 0, std::max(0, int(notes.size()) - 3));
  for (int i = s.statusTop; i < std::min(s.statusTop + 3, int(notes.size())); ++i)
    label(22, 478 + (i - s.statusTop) * 17, notes[i], 665);
  if (notes.size() > 3)
    a.rect(x + 703, y + 478 + (s.statusTop * 38) / (notes.size() - 3), 13, 14, p.line);
  button(15, 545, 90, "Check", Check);
  button(112, 545, 106, "Playtest", Play);
  button(225, 545, 116, "Export ZIP", Package);
  button(578, 545, 143, "Save project", Save);
  if (s.popup != Close) {
    auto &pick = s.choices[s.popup];
    int count = int(pick.options.size()), rows = std::min(10, count);
    s.optionTop = std::clamp(s.optionTop, 0, count - rows);
    box(drop.x, drop.y + 26, drop.w, rows * 20 + 6, p.field);
    for (int i = 0; i < rows; ++i) {
      int at = s.optionTop + i, t = drop.y + 29 + i * 20;
      row(drop.x + 3, t, drop.w - 6, at == pick.selected, Option, at);
      label(drop.x + 8, t + 2, pick.options[at], drop.w - 16);
    }
  }
}
void ModManager::event(Editor &app, const SDL_Event &e) {
  auto hold = state;
  auto &s = *hold;
  try {
    if (e.type == SDL_EVENT_MOUSE_BUTTON_DOWN && e.button.button == SDL_BUTTON_LEFT) {
      SDL_Point pt{int(e.button.x) - s.x, int(e.button.y) - s.y};
      for (auto it = s.buttons.rbegin(); it != s.buttons.rend(); ++it)
        if (SDL_PointInRect(&pt, &it->rect))
          return s.perform(it->action, it->index, app);
      s.popup = Close;
      s.typing = false;
    } else if (e.type == SDL_EVENT_MOUSE_WHEEL) {
      int delta = e.wheel.y < 0 ? 1 : -1;
      if (s.popup != Close)
        s.optionTop += delta;
      else if (e.wheel.mouse_y - s.y >= 474)
        s.statusTop += delta;
      else if (e.wheel.mouse_y - s.y < 210)
        s.depTop = std::clamp(s.depTop + delta, 0,
                              std::max(0, int(s.config.dependencies.size()) - 3));
      else
        s.ruleTop = std::clamp(s.ruleTop + delta, 0,
                               std::max(0, int(s.config.overrides.size()) - 5));
    } else if (e.type == SDL_EVENT_TEXT_INPUT && s.typing) {
      string text = e.text.text;
      auto &v = s.config.version;
      if (!text.empty() && text.find_first_not_of("0123456789.") == string::npos &&
          (s.replace ? 0 : v.size()) + text.size() <= 14) {
        v = (s.replace ? string{} : v) + text;
        s.replace = false;
        s.modified();
      }
    } else if (e.type == SDL_EVENT_KEY_DOWN) {
      auto k = e.key.key;
      if (k == SDLK_ESCAPE)
        return s.perform(Close, 0, app);
      if (k == SDLK_S && (e.key.mod & SDL_KMOD_CTRL))
        return s.save();
      if (s.typing) {
        if (k == SDLK_RETURN)
          s.typing = false;
        else if (k == SDLK_A && (e.key.mod & SDL_KMOD_CTRL))
          s.replace = true;
        else if (k == SDLK_BACKSPACE && !s.config.version.empty()) {
          if (s.replace)
            s.config.version.clear();
          else
            s.config.version.pop_back();
          s.replace = false;
          s.modified();
        }
      } else if (s.popup != Close) {
        if (k == SDLK_UP)
          --s.optionTop;
        if (k == SDLK_DOWN)
          ++s.optionTop;
      }
    }
  } catch (const std::exception &error) {
    s.status = error.what();
  }
}
