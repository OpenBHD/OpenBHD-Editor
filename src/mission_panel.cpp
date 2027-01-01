#include "interface.hpp"
#include "icons.hpp"
#include <charconv>
#include <stdexcept>

namespace {
constexpr const char *fields[] = {"Mission title", "Environment",  "Fog distance (m)",
                                  "Map zoom",      "North marker", "Save limit",
                                  "Player starts"};
constexpr const char *help[] = {
    "Up to 31 Latin-1 characters.",
    "Use Left or Right to cycle through the installed skies.",
    "Zero uses the environment's fog distance.",
    "Use a value from 0 to 0.99999.",
    "Reverse the north marker on the mission map.",
    "Choose a value from 0 to 9.",
    "One start for solo play. Two to four for co-op."};
const std::vector<string> &options(int field) {
  static const std::vector<string> north{"Normal", "Reverse"};
  return field == 1 ? editor::Document::environments() : north;
}
int choiceIndex(int field, const string &value) {
  const auto &list = options(field);
  auto it = std::find(list.begin(), list.end(), value);
  return it == list.end() ? 0 : int(it - list.begin());
}
string decimal(float f) {
  char b[64];
  auto result = std::to_chars(b, b + sizeof b, f);
  return string(b, result.ptr);
}
template <class T> T number(const string &s, int field) {
  T n{};
  auto end = s.data() + s.size();
  auto read = std::from_chars(s.data(), end, n);
  if (read.ec != std::errc() || read.ptr != end)
    throw std::runtime_error(string("Enter a number for ") + fields[field] + ".");
  return n;
}
} // namespace
void Editor::openMissionPanel(bool review) {
  auto data = doc.settings();
  auto &d = missionPanel;
  d = {};
  d.review = review;
  d.open = true;
  d.replace = true;
  d.values[0] = data.title;
  d.values[1] = data.environment;
  d.values[2] = to_string(data.fog);
  d.values[3] = decimal(data.zoom);
  d.values[4] = data.reverse ? "Reverse" : "Normal";
  d.values[5] = to_string(data.saves);
  d.values[6] = to_string(data.starts);
  if (review)
    d.report = doc.review();
}

void Editor::stepSetting(int direction) {
  auto &d = missionPanel;
  auto &value = d.values[d.field];
  d.error.clear();
  d.replace = true;
  if (d.field == 1) {
    const auto &skies = doc.environments();
    int i = int(std::find(skies.begin(), skies.end(), value) - skies.begin());
    int n = int(skies.size());
    if (n)
      value = skies[(i == n && direction > 0) ? 0 : (i + n + direction) % n];
  } else if (d.field == 4)
    value = value == "Normal" ? "Reverse" : "Normal";
  else if (d.field > 0) {
    float n = 0;
    auto r = std::from_chars(value.data(), value.data() + value.size(), n);
    if (r.ec != std::errc() || !std::isfinite(n))
      n = 0;
    if (d.field == 3)
      value =
          decimal(std::clamp(std::round(n * 100 + direction) / 100.f, 0.f, .99999f));
    else
      value = to_string(int(std::clamp(n + direction * (d.field == 2 ? 10 : 1),
                                       d.field == 6 ? 1.f : 0.f,
                                       d.field == 2   ? 65535.f
                                       : d.field == 5 ? 9.f
                                                      : 4.f)));
  }
}

void Editor::drawMissionPanel() {
  auto &d = missionPanel;
  const int w = 490, h = d.review ? 337 : 399, x = (width - w) / 2,
            y = (height - h) / 2;
  hits.clear();
  auto close = [this] { missionPanel.open = false; };
  rect(x, y, w, h, p.panel);
  frame(x, y, w, h, false);
  rect(x + 4, y + 4, w - 8, 26, p.active);
  string caption = d.review ? "Validate mission" : "General information";
  drawIcon(*c, caption, x + 10, y + 9, p.accent);
  label(x + 34, y + 9, caption, p.accent, true);
  button(x + w - 30, y + 5, 24, 23, "", "Close");
  hits.back().click = close;
  button(x + w - 116, y + h - 44, 100, 29, d.review ? "OK" : "Cancel", "Cancel",
         d.review);
  hits.back().click = close;
  if (d.review) {
    label(x + 17, y + 44, doc.title(), p.text, true, w - 34);
    label(x + 17, y + 71,
          to_string(doc.objects().size()) + " objects     " + to_string(doc.events()) +
              " events     " + to_string(doc.areas()) + " areas     " +
              to_string(d.report.starts) +
              (d.report.starts == 1 ? " start" : " starts"),
          p.text);
    rect(x + 16, y + 100, w - 32, 145, p.field);
    frame(x + 16, y + 100, w - 32, 145, true);
    int line = y + 113;
    if (d.report.warnings.empty())
      label(x + 26, line, "No issues found in the mission checks.", p.text);
    for (auto &s : d.report.warnings) {
      label(x + 26, line, s, p.text);
      line += 23;
    }
    label(x + 17, y + 258,
          "Checks starts, serial numbers and routes. Run a playtest for events.",
          p.muted, false, w - 34);
    return;
  }
  for (int i = 0; i < 7; ++i) {
    int row = y + 44 + 37 * i;
    int size = (i == 1 || i == 4 || !i) ? 311 : 249;
    bool selected = i == d.field;
    bool typed = i != 1 && i != 4;
    label(x + 16, row + 6, fields[i], p.text);
    rect(x + 162, row, size, 28, selected && d.replace ? p.active : p.field);
    frame(x + 162, row, size, 28, true);
    label(x + 170, row + 6, d.values[i] + (typed && selected && !d.replace ? "_" : ""),
          selected ? p.accent : p.text, false, size - 15);
    hits.push_back({{x + 162, row, size, 28}, [this, i] {
                      missionPanel.field = i;
                      missionPanel.replace = true;
                      if (i == 1 || i == 4)
                        missionPanel.choice = choiceIndex(i, missionPanel.values[i]);
                    }});
    if (!i)
      continue;
    if (!typed) {
      rect(x + 446, row + 2, 25, 24, p.panel);
      frame(x + 446, row + 2, 25, 24, d.choice >= 0 && selected);
      drawIcon(*c, "Drop down", x + 450, row + 6, p.text);
      continue;
    }
    for (int step : {-1, 1}) {
      button(x + (step < 0 ? 414 : 445), row, 28, 28, "",
             step < 0 ? "Decrease" : "Increase");
      hits.back().click = [this, i, step] {
        missionPanel.field = i;
        stepSetting(step);
      };
    }
  }
  label(x + 16, y + 310, d.error.empty() ? help[d.field] : d.error,
        d.error.empty() ? p.muted : p.accent, false, w - 32);
  rect(x + 16, y + 342, w - 32, 1, p.line);
  button(x + w - 223, y + h - 44, 100, 29, "Apply", "Apply", true);
  hits.back().click = [this] {
    SDL_Event key{};
    key.type = SDL_EVENT_KEY_DOWN;
    key.key.key = SDLK_RETURN;
    missionPanelEvent(key);
  };
  if (d.choice >= 0) {
    auto &list = options(d.field);
    int cols = d.field == 1 ? 2 : 1;
    int rows = (int(list.size()) + cols - 1) / cols;
    auto &box = d.popup;
    box = {x + 162, y + 44 + 37 * d.field + 28, 310, 24 * rows + 4};
    rect(box.x, box.y, box.w, box.h, p.field);
    frame(box.x, box.y, box.w, box.h, false);
    for (int i = 0; i < int(list.size()); ++i) {
      int left = box.x + 2 + (i % cols) * (306 / cols),
          top = box.y + 2 + 24 * (i / cols);
      if (d.choice == i)
        rect(left, top, 306 / cols, 24, theme == 4 ? 0x000080 : p.active);
      auto ink = theme == 4 && d.choice == i ? 0xffffff : p.text;
      if (list[i] == d.values[d.field])
        drawIcon(*c, "Checked", left + 4, top + 4, ink);
      label(left + 26, top + 4, list[i], ink);
    }
  }
}
void Editor::missionPanelEvent(const SDL_Event &e) {
  auto &d = missionPanel;
  auto &v = d.values[d.field];
  bool typed = d.field != 1 && d.field != 4;
  if (d.choice >= 0) {
    const auto &list = options(d.field);
    int cols = d.field == 1 ? 2 : 1;
    if (e.type == SDL_EVENT_MOUSE_BUTTON_DOWN || e.type == SDL_EVENT_MOUSE_MOTION) {
      bool click = e.type == SDL_EVENT_MOUSE_BUTTON_DOWN;
      int x = int(click ? e.button.x : e.motion.x) - d.popup.x - 2;
      int y = int(click ? e.button.y : e.motion.y) - d.popup.y - 2;
      if (x >= 0 && x < 306 && y >= 0 && y < d.popup.h - 4) {
        int i = y / 24 * cols + x / (306 / cols);
        if (i < int(list.size())) {
          if (i != d.choice)
            redraw();
          d.choice = i;
          if (click && e.button.button == SDL_BUTTON_LEFT)
            v = list[i];
        }
      }
      if (click)
        d.choice = -1;
    } else if (e.type == SDL_EVENT_KEY_DOWN) {
      int n = int(list.size());
      switch (e.key.key) {
      case SDLK_ESCAPE:
        d.choice = -1;
        break;
      case SDLK_UP:
        d.choice = (d.choice + n - cols) % n;
        break;
      case SDLK_DOWN:
        d.choice = (d.choice + cols) % n;
        break;
      case SDLK_RIGHT:
        d.choice = (d.choice + 1) % n;
        break;
      case SDLK_LEFT:
        d.choice = (d.choice + n - 1) % n;
        break;
      case SDLK_HOME:
        d.choice = 0;
        break;
      case SDLK_END:
        d.choice = n - 1;
        break;
      case SDLK_RETURN:
      case SDLK_KP_ENTER:
      case SDLK_SPACE:
        v = list[d.choice];
        d.choice = -1;
        break;
      }
    }
    return;
  }
  if (e.type == SDL_EVENT_MOUSE_BUTTON_DOWN && e.button.button == SDL_BUTTON_LEFT) {
    SDL_Point at{int(e.button.x), int(e.button.y)};
    for (auto &hit : hits)
      if (SDL_PointInRect(&at, &hit.box)) {
        hit.click();
        return;
      }
  }
  if (e.type == SDL_EVENT_KEY_DOWN) {
    auto k = e.key.key;
    if (!typed && (k == SDLK_SPACE || k == SDLK_F4)) {
      d.choice = choiceIndex(d.field, v);
      return;
    }
    if (k == SDLK_ESCAPE) {
      d.open = false;
      return;
    }
    if (k == SDLK_RETURN || k == SDLK_KP_ENTER) {
      if (e.key.repeat)
        return;
      if (d.review) {
        d.open = false;
        return;
      }
      try {
        auto data = doc.settings();
        data.title = d.values[0];
        data.environment = d.values[1];
        data.fog = number<int>(d.values[2], 2);
        data.zoom = number<float>(d.values[3], 3);
        data.reverse = d.values[4] == "Reverse";
        data.saves = number<int>(d.values[5], 5);
        data.starts = number<int>(d.values[6], 6);
        bool changed = data.starts != int(doc.starts().size());
        doc.applySettings(data);
        if (changed) {
          group = doc.starts();
          sel = int(group.at(0));
          placing = -1;
        }
        d.open = false;
        title();
      } catch (const std::exception &error) {
        d.error = error.what();
      }
      return;
    }
    if (d.review)
      return;
    if (k == SDLK_TAB || k == SDLK_DOWN || k == SDLK_UP) {
      bool back = k == SDLK_UP || (k == SDLK_TAB && (e.key.mod & SDL_KMOD_SHIFT));
      d.field = (d.field + (back ? 6 : 1)) % 7;
      d.replace = true;
      d.error.clear();
    } else if (k == SDLK_LEFT || k == SDLK_RIGHT)
      stepSetting(k == SDLK_LEFT ? -1 : 1);
    else if (typed && k == SDLK_A && (e.key.mod & SDL_KMOD_CTRL))
      d.replace = true;
    else if (typed && k == SDLK_BACKSPACE) {
      if (d.replace)
        v.clear();
      else if (!v.empty()) {
        auto i = v.size() - 1;
        while (i && (v[i] & 192) == 128)
          --i;
        v.resize(i);
      }
      d.replace = false;
    }
  }
  if (!d.review && typed && e.type == SDL_EVENT_TEXT_INPUT) {
    string text = e.text.text;
    if (d.field && text.find_first_not_of(d.field == 3 ? "0123456789."
                                                       : "0123456789") != string::npos)
      return;
    if ((d.replace ? 0 : v.size()) + text.size() > (d.field ? 12 : 62))
      return;
    if (d.replace)
      v.clear();
    v += text;
    d.replace = false;
    d.error.clear();
  }
}
