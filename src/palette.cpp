#include "interface.hpp"
#include "commands.hpp"
#include "icons.hpp"
#include <sstream>
namespace {
string lower(string s) {
  for (auto &ch : s)
    ch = char(SDL_tolower(static_cast<unsigned char>(ch)));
  return s;
}
string menuCategory(const string &name) {
  for (auto &section : commands::sections)
    if (std::find(section.commands.begin(), section.commands.end(), name) !=
        section.commands.end())
      return section.title;
  return {};
}
string aliases(const string &name) {
  if (name == "Benchmark")
    return "profiler performance timing fps frame time";
  if (name == "Controls")
    return "settings keyboard bindings keys keybinds shortcuts preferences";
  if (name == "Waypoints")
    return "patrol route paths speed hold wait";
  if (name == "Heatmaps")
    return "heat map density";
  if (name == "Map editor")
    return "level creator atlas";
  if (name == "New mission" || name == "New map" || name == "New mod")
    return "create mission map";
  if (name == "Texture editor")
    return "paint pbr roughness normal metallic material";
  if (name == "Animation editor")
    return "animate keyframes timeline";
  if (name == "Customize...")
    return "theme colors skin";
  if (name == "Play in viewport")
    return "test playtest";
  return {};
}
constexpr int shown = 10;
} // namespace
void Editor::filterCommands() {
  matches.clear();
  match = 0;
  std::vector<std::pair<int, string>> ranked;
  for (auto &section : commands::sections)
    for (const auto &name : section.commands) {
      if (name.empty() || name == "Command palette" ||
          std::find(matches.begin(), matches.end(), name) != matches.end())
        continue;
      auto caption = lower(name);
      auto search = caption + " " + lower(section.title) + " " + aliases(name) + " " +
                    lower(bindings.label(name));
      int score = caption == term                      ? 0
                  : caption.rfind(term, 0) == 0        ? 1
                  : caption.find(term) != string::npos ? 2
                                                       : 3;
      std::istringstream words(term);
      string word;
      bool found = true;
      while (words >> word) {
        if (search.find(word) != string::npos)
          continue;
        size_t at = 0;
        for (char ch : word) {
          at = caption.find(ch, at);
          if (at == string::npos) {
            found = false;
            break;
          }
          ++at;
        }
        score = 4;
      }
      if (!found)
        continue;
      auto recent = std::find(recentCommands.begin(), recentCommands.end(), name);
      if (term.empty() && recent != recentCommands.end())
        score = int(recent - recentCommands.begin()) - 10;
      matches.push_back(name);
      ranked.emplace_back(score, name);
    }
  std::stable_sort(ranked.begin(), ranked.end(),
                   [](auto &a, auto &b) { return a.first < b.first; });
  for (size_t i = 0; i < ranked.size(); ++i)
    matches[i] = ranked[i].second;
}
void Editor::runMatch(int index) {
  if (index < 0 || index >= int(matches.size()))
    return;
  auto name = matches[index];
  recentCommands.erase(std::remove(recentCommands.begin(), recentCommands.end(), name),
                       recentCommands.end());
  recentCommands.insert(recentCommands.begin(), name);
  if (recentCommands.size() > 6)
    recentCommands.pop_back();
  findPanel = false;
  action(name);
}
void Editor::drawFind() {
  const int w = 588, h = 427, x = (width - w) / 2, y = (height - h) / 2;
  hits.clear();
  hints.clear();
  rect(x, y, w, h, p.panel);
  frame(x, y, w, h, false);
  rect(x + 4, y + 4, w - 8, 27, p.active);
  drawIcon(*c, "Command palette", x + 11, y + 9, p.accent);
  label(x + 36, y + 9, "Command palette", p.accent, true);
  button(x + w - 30, y + 5, 24, 24, "", "Close");
  hits.back().click = [this] { findPanel = false; };
  rect(x + 12, y + 40, w - 24, 32, p.field);
  frame(x + 12, y + 40, w - 24, 32, true);
  drawIcon(*c, "Find", x + 21, y + 48, p.muted);
  label(x + 47, y + 48, term.empty() ? "Search commands or shortcuts" : term + "_",
        term.empty() ? p.muted : p.text, false, w - 134);
  label(x + w - 81, y + 48,
        to_string(matches.empty() ? 0 : match + 1) + " of " + to_string(matches.size()),
        p.muted, false, 65);
  int start =
      std::clamp(match - shown / 2, 0, std::max(0, int(matches.size()) - shown));
  for (int i = start; i < std::min(start + shown, int(matches.size())); ++i) {
    auto &name = matches[i];
    int at = y + 81 + 30 * (i - start);
    if (i == match)
      rect(x + 12, at, w - 24, 29, p.active);
    auto color = i == match ? p.accent : p.text;
    drawIcon(*c, hasIcon(name) ? name : "Customize...", x + 22, at + 6, color);
    label(x + 48, at + 6, name, color, i == match, 270);
    label(x + 330, at + 6, menuCategory(name), p.muted);
    auto shortcut = bindings.label(name);
    label(x + w - 24 - c->width(shortcut), at + 6, shortcut, color);
    hits.push_back({{x + 12, at, w - 24, 29}, [this, i] { runMatch(i); }});
  }
  if (matches.empty())
    label(x + 18, y + 92, "No commands found", p.muted);
  rect(x + 12, y + h - 39, w - 24, 1, p.line);
  label(x + 16, y + h - 28, "Enter to run     Tab to edit shortcut     Esc to cancel",
        p.muted);
}
void Editor::findEvent(const SDL_Event &e) {
  auto move = [&](int i) {
    match = std::clamp(i, 0, std::max(0, int(matches.size()) - 1));
  };
  if (e.type == SDL_EVENT_TEXT_INPUT) {
    for (char ch : string(e.text.text))
      if (ch >= 32 && ch <= 126 && term.size() < 42)
        term += char(SDL_tolower(ch));
    filterCommands();
  } else if (e.type == SDL_EVENT_KEY_DOWN) {
    switch (e.key.key) {
    case SDLK_ESCAPE:
      findPanel = false;
      break;
    case SDLK_UP:
      move(match - 1);
      break;
    case SDLK_DOWN:
      move(match + 1);
      break;
    case SDLK_PAGEUP:
      move(match - shown);
      break;
    case SDLK_PAGEDOWN:
      move(match + shown);
      break;
    case SDLK_HOME:
      move(0);
      break;
    case SDLK_END:
      move(int(matches.size()) - 1);
      break;
    case SDLK_TAB:
      if (!matches.empty() && !e.key.repeat) {
        findPanel = false;
        bindings.open(matches[match]);
      }
      break;
    case SDLK_BACKSPACE:
      if (e.key.mod & SDL_KMOD_CTRL)
        term.clear();
      else if (!term.empty())
        term.pop_back();
      filterCommands();
      break;
    case SDLK_RETURN:
    case SDLK_KP_ENTER:
      if (!e.key.repeat)
        runMatch(match);
      break;
    }
  } else if (e.type == SDL_EVENT_MOUSE_WHEEL)
    move(match - int(e.wheel.y));
  else if (e.type == SDL_EVENT_MOUSE_BUTTON_DOWN &&
           e.button.button == SDL_BUTTON_LEFT) {
    SDL_Point pt{int(e.button.x), int(e.button.y)};
    for (auto &hit : hits)
      if (SDL_PointInRect(&pt, &hit.box)) {
        auto click = hit.click;
        click();
        return;
      }
    if (std::abs(pt.x - width / 2) > 294 || std::abs(pt.y - height / 2) > 214)
      findPanel = false;
  }
}
