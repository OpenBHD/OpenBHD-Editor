#include "script.hpp"
#include "atomic.hpp"
#include "interface.hpp"
#include <memory>
namespace {
constexpr size_t limit = 1024 * 1024;
string lower(string s) {
  for (char &c : s)
    if (c >= 'A' && c <= 'Z')
      c += 32;
  return s;
}
string utf8(const string &data) {
  string s;
  for (unsigned char c : data) {
    if (c >= 128)
      s += char(192 | (c >> 6));
    s += char(c >= 128 ? 128 | (c & 63) : c);
  }
  return s;
}
string latin(const char *data, const string &ending) {
  string out;
  while (data && *data) {
    unsigned char c = *data++;
    if (c == 13 || c == 10) {
      if (c == 13 && *data == 10)
        ++data;
      out += ending;
    } else if (c < 128)
      out += char(c);
    else if ((c == 194 || c == 195) && (*data & 192) == 128)
      out += char(((c & 3) << 6) | (*data++ & 63));
    else
      throw std::runtime_error("WAC scripts require Latin-1 text");
    if (out.size() > limit)
      throw std::runtime_error("Clipboard too large");
  }
  return out;
}
} // namespace
void Script::open(fs::path p) {
  if (lower(p.extension().string()) != ".wac")
    throw std::runtime_error("Expected a .wac path");
  p = fs::absolute(p);
  bool found = false;
  for (auto &f : fs::directory_iterator(p.parent_path())) {
    if (lower(f.path().filename().u8string()) != lower(p.filename().u8string()))
      continue;
    if (found)
      throw std::runtime_error("Ambiguous WAC filename");
    p = f.path();
    found = true;
  }
  string text;
  if (found) {
    if (!fs::is_regular_file(fs::symlink_status(p)))
      throw std::runtime_error("Choose a regular WAC up to 1 MiB");
    auto size = fs::file_size(p);
    if (size > limit)
      throw std::runtime_error("Script too large");
    text.resize(size);
    std::ifstream in(p, std::ios::binary);
    if (!in.read(text.data(), text.size()) || text.find('\0') != string::npos)
      throw std::runtime_error("Invalid WAC text");
  }
  eol = text.empty() || text.find("\r\n") != string::npos ? "\r\n" : "\n";
  path = p;
  saved = text;
  current = {text};
  undo.clear();
  redo.clear();
  top = left = 0;
  index();
}
void Script::save() {
  if (path.empty())
    throw std::runtime_error("No WAC open");
  writeAtomic(path, current.text);
  saved = current.text;
}
void Script::index() {
  starts.assign(1, 0);
  for (size_t i = 0; i < current.text.size(); ++i)
    if (current.text[i] == '\n')
      starts.push_back(i + 1);
}
size_t Script::endOf(size_t line) const {
  if (line + 1 == starts.size())
    return current.text.size();
  size_t pos = starts[line + 1] - 1;
  return pos > starts[line] && current.text[pos - 1] == '\r' ? pos - 1 : pos;
}
void Script::replace(const string &value) {
  auto a = std::min(current.caret, current.anchor),
       b = std::max(current.caret, current.anchor);
  if (current.text.size() - (b - a) + value.size() > limit)
    throw std::runtime_error("WAC exceeds 1 MiB");
  undo.push_back(current);
  if (undo.size() > 32)
    undo.erase(undo.begin());
  redo.clear();
  current.text.replace(a, b - a, value);
  current.anchor = current.caret = a + value.size();
  index();
}
void Script::event(const SDL_Event &e) {
  if (e.type == SDL_EVENT_MOUSE_BUTTON_DOWN || e.type == SDL_EVENT_KEY_DOWN ||
      e.type == SDL_EVENT_TEXT_INPUT)
    scrolling = false;
  auto &pos = current.caret;
  auto &anchor = current.anchor;
  auto &s = current.text;
  auto line = size_t(std::upper_bound(starts.begin(), starts.end(), pos) -
                     starts.begin() - 1);
  auto move = [&](size_t dest, bool shift) {
    pos = dest;
    if (!shift)
      anchor = pos;
  };
  if (e.type == SDL_EVENT_MOUSE_BUTTON_DOWN &&
      e.button.button == SDL_BUTTON_LEFT && e.button.y >= 36) {
    auto n = std::min(top + size_t((e.button.y - 36) / 19), starts.size() - 1);
    move(std::min(endOf(n), starts[n] + left +
                                size_t(std::max(0.f, e.button.x - 60) / 9)),
         SDL_GetModState() & SDL_KMOD_SHIFT);
  }
  if (e.type == SDL_EVENT_MOUSE_WHEEL) {
    scrolling = true;
    int y = std::clamp(int(e.wheel.y), -10, 10);
    top = size_t(std::clamp(int(top) - y * 3, 0, int(starts.size() - 1)));
    return;
  }
  if (e.type == SDL_EVENT_TEXT_INPUT)
    replace(latin(e.text.text, eol));
  if (e.type != SDL_EVENT_KEY_DOWN)
    return;
  auto key = e.key.key;
  bool shift = e.key.mod & SDL_KMOD_SHIFT;
  if (e.key.mod & SDL_KMOD_CTRL) {
    if (key == SDLK_S)
      save();
    if (key == SDLK_A) {
      anchor = 0;
      pos = s.size();
    }
    if ((key == SDLK_C || key == SDLK_X) && pos != anchor) {
      auto a = std::min(pos, anchor);
      if (!SDL_SetClipboardText(
              utf8(s.substr(a, std::max(pos, anchor) - a)).c_str()))
        throw std::runtime_error(SDL_GetError());
      if (key == SDLK_X)
        replace("");
    }
    if (key == SDLK_V) {
      std::unique_ptr<char, decltype(&SDL_free)> text(SDL_GetClipboardText(),
                                                      SDL_free);
      if (text && *text)
        replace(latin(text.get(), eol));
    }
    if (key == SDLK_Z || key == SDLK_Y) {
      bool back = key == SDLK_Z && !shift;
      auto &from = back ? undo : redo;
      auto &to = back ? redo : undo;
      if (!from.empty()) {
        to.push_back(std::move(current));
        current = std::move(from.back());
        from.pop_back();
        index();
      }
    }
    if (key == SDLK_HOME || key == SDLK_END)
      move(key == SDLK_HOME ? 0 : s.size(), shift);
    return;
  }
  size_t prev = pos == starts[line] ? (line ? endOf(line - 1) : 0) : pos - 1;
  size_t next = pos == endOf(line)
                    ? (line + 1 < starts.size() ? starts[line + 1] : s.size())
                    : pos + 1;
  if (key == SDLK_BACKSPACE || key == SDLK_DELETE) {
    if (anchor == pos)
      anchor = key == SDLK_DELETE ? next : prev;
    if (anchor != pos)
      replace("");
  } else if (key == SDLK_RETURN || key == SDLK_KP_ENTER)
    replace(eol);
  else if (key == SDLK_TAB)
    replace("    ");
  else if (key == SDLK_LEFT || key == SDLK_RIGHT)
    move(key == SDLK_LEFT ? prev : next, shift);
  else if (key == SDLK_HOME || key == SDLK_END)
    move(key == SDLK_HOME ? starts[line] : endOf(line), shift);
  else if (key == SDLK_DOWN || key == SDLK_UP || key == SDLK_PAGEUP ||
           key == SDLK_PAGEDOWN) {
    size_t step = (key == SDLK_DOWN || key == SDLK_UP) ? 1 : rows;
    size_t n = (key == SDLK_DOWN || key == SDLK_PAGEDOWN)
                   ? std::min(starts.size() - 1, line + step)
                   : line - std::min(step, line);
    move(std::min(endOf(n), starts[n] + pos - starts[line]), shift);
  }
}
void Script::draw(Canvas &c) {
  auto p = colors[std::clamp(theme, 0, 4)];
  auto box = [&](int x, int y, int w, int h, uint32_t color) {
    if (x >= c.w)
      return;
    for (int r = y; r < std::min(c.h, y + h); ++r)
      std::fill_n(c.pixels.begin() + r * c.w + x, std::min(w, c.w - x), color);
  };
  rows = size_t(std::max(1, (c.h - 70) / 19));
  cols = size_t(std::max(1, (c.w - 75) / 9));
  auto pos = current.caret, anchor = current.anchor;
  size_t line = std::upper_bound(starts.begin(), starts.end(), pos) -
                starts.begin() - 1,
         col = pos - starts[line];
  if (!scrolling)
    top = std::clamp(top, line + 1 - std::min(rows, line + 1), line);
  left = std::clamp(left, col + 1 - std::min(cols, col + 1), col);
  box(0, 0, c.w, c.h, p.panel);
  box(56, 36, c.w, rows * 19, p.field);
  c.text(12, 10, path.filename().u8string() + (dirty() ? " *" : ""), p.accent,
         true);
  c.text(12, c.h - 24,
         "Ctrl+S Save     Ctrl+Z Undo     Ctrl+Y Redo     Ctrl+E Return to "
         "mission",
         p.text);
  c.text(c.w - 175, c.h - 24,
         "Line " + to_string(line + 1) + "    Col " + to_string(col + 1),
         p.accent);
  for (size_t i = top; i < starts.size() && i < top + rows; ++i) {
    int y = 36 + int(i - top) * 19;
    c.text(5, y, to_string(i + 1), i == line ? p.accent : p.muted);
    for (size_t j = starts[i] + left;
         j <= endOf(i) && j < starts[i] + left + cols; ++j) {
      int x = 62 + int(j - starts[i] - left) * 9;
      if (j >= std::min(anchor, pos) && j < std::max(anchor, pos))
        box(x, y, 9, 19, p.active);
      if (j < endOf(i) && current.text[j] != '\t')
        c.text(x, y, utf8(current.text.substr(j, 1)), p.text);
      if (j == pos)
        box(x, y, 1, 17, p.accent);
    }
  }
}
