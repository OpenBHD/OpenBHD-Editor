#include "interface.hpp"
#include "renderer.hpp"
static const std::vector<std::vector<string>> items = {
    {"New", "Open", "Campaign", "Save", "Save as", "Local history", "Script",
     "Playtest", "Exit"},
    {"Find", "Undo", "Redo", "Copy", "Paste", "Paste at view center", "Duplicate",
     "Delete"},
    {
        "Grid",
        "Markers",
        "Wireframe",
        "Objects",
        "Info",
        "Minimap",
        "Split view",
        "Split horizontally",
        "Split vertically",
        "Vehicles",
        "Buildings",
        "Mission markers",
        "People",
        "Swap Grid and Show",
        "Reset layout",
        "Software",
#ifdef OPENBHD_GL
        "OpenGL",
#endif
#ifdef OPENBHD_GPU
        "Vulkan",
#endif
    },
    {"Top View", "3D View", "Focus", "Mission map", "Return to camera", "North up",
     "Pop out map", "Pop out camera", "Close second window", "Save position 1",
     "Save position 2", "Save position 3", "Recall position 1", "Recall position 2",
     "Recall position 3"},
    {"Graphite", "Maritime", "Woodland", "Limestone", "Classic light", "Classic dark",
     "Customize..."},
    {"Welcome", "Tutorials", "Controls", "Find command"},
    {"Terrain brush", "Raise", "Lower", "Water +0.5", "Water -0.5", "Undo terrain",
     "Redo terrain"},
    {"Customize...", "Areas", "Place marker", "Scene tools", "Mission debugger",
     "Solo start", "2 player starts", "3 player starts", "4 player starts", "Events",
     "Script", "Model viewer", "New model","Import model", "Texture editor", "Sound editor",
     "Cinematics","Dialogue","Navigation","Graphics and weather","Benchmark"}};

void Editor::menus(int left) {
  int y = 27;
  const int rowHeight = std::min(28,(height-y-3)/int(items[menu].size()));
  rect(left - 1, y - 1, 284, int(items[menu].size()) * rowHeight + 4, p.line);
  for (auto &s : items[menu]) {
    rect(left, y, 282, rowHeight, p.panel);
    bool active = menu == 4 && theme < 6 && s == items[4][theme];
    if (s == preview::name())
      active = true;
    button(left, y, 282, rowHeight, s, s, active, true, true);
    auto shortcut = bindings.label(s);
    if (!shortcut.empty())
      label(left + 272 - c->width(shortcut), y + 6, shortcut, p.muted);
    y += rowHeight;
  }
}
void Editor::filterCommands() {
  matches.clear();
  match = 0;
  for (const auto &section : items)
    for (auto &name : section) {
      string folded = name;
      for (auto &ch : folded)
        if (ch >= 'A' && ch <= 'Z')
          ch += 32;
      if (name != "Find command" && folded.find(term) != string::npos &&
          std::find(matches.begin(), matches.end(), name) == matches.end())
        matches.push_back(name);
    }
}
void Editor::drawFind() {
  int x = width / 2 - 185, y = height / 2 - 193;
  hits.clear();
  rect(x, y, 370, 386, p.line);
  rect(x + 1, y + 1, 368, 384, p.panel);
  label(x + 14, y + 12, "Find command", p.text, true);
  rect(x + 12, y + 42, 346, 30, p.field);
  label(x + 18, y + 49, term + "_", p.accent, false, 330);
  int start = std::max(0, match - 8);
  for (int i = start; i < int(matches.size()) && i < start + 9; i++) {
    auto name = matches[i];
    int at = y + 81 + (i - start) * 29;
    button(x + 12, at, 346, 28, name, name, i == match, true, true);
  }
  if (matches.empty())
    label(x + 16, y + 88, "No matches", p.muted);
  label(x + 14, y + 353, "Enter to run     Esc to cancel", p.muted);
}
void Editor::findEvent(const SDL_Event &e) {
  if (e.type == SDL_EVENT_TEXT_INPUT) {
    for (char ch : string(e.text.text))
      if (ch >= 32 && ch <= 126 && term.size() < 36)
        term += char(SDL_tolower(ch));
    filterCommands();
  } else if (e.type == SDL_EVENT_KEY_DOWN) {
    switch (e.key.key) {
    case SDLK_ESCAPE:
      findPanel = false;
      break;
    case SDLK_UP:
      match = std::max(0, match - 1);
      break;
    case SDLK_DOWN:
      if (match + 1 < int(matches.size()))
        ++match;
      break;
    case SDLK_BACKSPACE:
      if (!term.empty())
        term.pop_back();
      filterCommands();
      break;
    case SDLK_RETURN:
      if (!matches.empty() && !e.key.repeat) {
        findPanel = false;
        action(matches[match]);
      }
      break;
    }
  } else if (e.type == SDL_EVENT_MOUSE_BUTTON_DOWN) {
    SDL_Point pt{int(e.button.x), int(e.button.y)};
    findPanel = false;
    for (auto &hit : hits)
      if (SDL_PointInRect(&pt, &hit.box)) {
        hit.click();
        return;
      }
  }
}
