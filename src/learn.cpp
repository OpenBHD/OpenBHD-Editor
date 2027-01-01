#include "learn.hpp"
#include "atomic.hpp"
#include "icons.hpp"
#include "interface.hpp"
#include <sstream>
namespace {
struct Step {
  const char *control, *heading, *body;
};
struct Lesson {
  const char *name, *icon;
  Step tasks[4];
};
constexpr Lesson chapters[] = {
    {"Navigate a mission",
     "Top View",
     {{"menu0", "Open a mission",
       "Choose File then Campaign and select your game folder. Pick a mission. "
       "If you already have one open, continue."},
      {"Top View", "Find your position",
       "Choose Top View. Drag with the middle mouse button to pan. Roll the "
       "wheel to zoom."},
      {"3D View", "Look around",
       "Choose 3D View. Hold the right mouse button and drag to orbit the "
       "camera."},
      {"Objects", "Find an object",
       "Open Objects. Search for a model name or serial number and select a "
       "result to focus the camera."}}},
    {"Place an actor",
     "Move",
     {{"Library", "Choose an actor",
       "Open Library on a campaign map. Pick an actor to copy from the list of "
       "types used in this mission."},
      {"Top View", "Pick a position",
       "Switch to Top View and click the ground to place the copy. Press Esc "
       "to cancel placement."},
      {"Info", "Check the assignment",
       "Open Info. Check the team, group and route inherited from the original "
       "actor before using the copy."},
      {"Ground", "Set the height",
       "Use Ground to move the actor to the terrain surface. Check the "
       "position in 3D View."}}},
    {"Shape land and water",
     "Ground",
     {{"Top View", "Work from above",
       "Open a campaign map and choose Top View. Find a clear patch of land "
       "near water."},
      {"menu6", "Sculpt the land",
       "Choose Terrain then Raise. Use the bracket keys to change the brush "
       "size and click the land. Press Esc when finished."},
      {"menu6", "Adjust the shoreline",
       "In Terrain, raise or lower the water level by half a metre. Check the "
       "nearby buildings and player starts."},
      {"menu6", "Review your changes",
       "Return to 3D View. Use Undo terrain or Redo terrain in Terrain to "
       "compare the results."}}},
    {"Inspect a model and paint a texture",
     "3D View",
     {{"Objects", "Choose a model",
       "Select a vehicle or building under Objects. Use one with visible "
       "geometry in 3D View."},
      {"menu7", "Inspect the mesh",
       "Choose Tools then Model viewer. Rotate the model to check its shape. "
       "Press Esc to return."},
      {"menu7", "Open a texture",
       "Choose Tools then Texture editor. Open an uncompressed 24-bit or "
       "32-bit BMP or TGA file."},
      {"menu7", "Keep a copy",
       "Right-click to sample a color and paint with the left button. Save a "
       "copy before closing the texture editor."}}},
    {"Edit an event",
     "Events",
     {{"Events", "Choose an event",
       "Open Events. Select an existing event and review its delay and "
       "interval."},
      {"Events", "Read the triggers",
       "Check the trigger records before changing a condition. Keep the "
       "original mission available for comparison."},
      {"Events", "Review the actions",
       "Review the actions and the objects they reference. Use Apply to keep "
       "edits or Revert to start over."},
      {"menu0", "Save separately",
       "Close Events and use Save as in File to write a new mission. Keep its "
       "related files together."}}},
    {"Prepare dialogue and camera views",
     "Focus",
     {{"menu7", "Open a recording",
       "Open Sound editor under Tools. Choose a 16-bit PCM WAV file. Check the "
       "waveform before you edit."},
      {"menu7", "Clean up the take",
       "Select a range and trim it. Try Fade in or Fade out, then save a copy "
       "and close the sound editor."},
      {"menu3", "Frame a view",
       "Select an actor, adjust the camera and choose Save position 1 in "
       "Camera."},
      {"menu3", "Compare two angles",
       "Move to another angle and save position 2. Recall each view in Camera. "
       "These bookmarks are for this session."}}},
    {"Check a mission",
     "Playtest",
     {{"Objects", "Find player starts",
       "Search for Player start in Objects. Visit each result and check for "
       "nearby walls or obstacles."},
      {"menu7", "Measure the viewport",
       "Run Benchmark under Tools. Repeat after your edits with the same "
       "window size to compare viewport performance."},
      {"menu0", "Save a test copy",
       "Choose Save as in File. Give your mission a new name and keep its "
       "related files beside it."},
      {"Playtest", "Run a solo test",
       "With the OpenBHD client installed, choose Playtest. Check the starting "
       "position and confirm the opening objectives."}}}};
constexpr int count = int(std::size(chapters));
constexpr int width = 600, height = 398, row = 28;
bool inside(SDL_Rect r, int x, int y) {
  SDL_Point pt{x, y};
  return SDL_PointInRect(&pt, &r);
}
} // namespace
void Learn::start(const std::filesystem::path &prefs, bool startup) {
  *this = Learn{};
  if (!prefs.empty()) {
    file = prefs.parent_path() / "tutorials.txt";
    int c, s, d, a;
    if (std::ifstream(file) >> c >> s >> d >> a && c >= 0 && c < count &&
        s >= 0 && s < 4 && d >= 0 && d < (1 << count) && (a == 0 || a == 1)) {
      seen = true;
      chapter = c;
      step = s;
      done = d;
      again = a;
    }
  }
  if (startup && (!seen || again))
    open(true);
}
void Learn::open(bool welcome) {
  mode = welcome ? Mode::Welcome : Mode::Lessons;
  selected = chapter;
  hint = {};
}
void Learn::persist(string &notice) {
  if (file.empty())
    return;
  try {
    writeAtomic(file, to_string(chapter) + " " + to_string(step) + " " +
                          to_string(done) + " " + to_string(again) + "\n");
  } catch (const std::exception &) {
    notice = "Could not save tutorial progress.";
  }
}
void Learn::target(const string &cmd, SDL_Rect r) {
  if (mode == Mode::Coach && cmd == chapters[chapter].tasks[step].control)
    hint = r;
}
void Learn::begin(string &notice) {
  if (selected != chapter)
    step = 0;
  chapter = selected;
  mode = Mode::Coach;
  hint = {};
  persist(notice);
}
void Learn::advance(int delta, string &notice) {
  step = std::max(0, step + delta);
  if (step == 4) {
    done |= 1 << chapter;
    step = 0;
    chapter = (chapter + 1) % count;
    mode = Mode::Hidden;
    notice = "Lesson complete. Open Help for the next lesson.";
  }
  hint = {};
  persist(notice);
}
void Learn::draw(Canvas &c, const Palette &p,
                 const std::function<uint32_t(int, int)> &sample) {
  if (!visible())
    return;
  auto rect = [&](int x, int y, int w, int h, uint32_t color) {
    int l = std::max(0, x), r = std::min(c.w, x + w);
    if (l >= r)
      return;
    for (int j = std::max(y, 0); j < std::min(c.h, y + h); j++)
      std::fill_n(c.pixels.begin() + size_t(j) * c.w + l, r - l, color);
  };
  auto frame = [&](SDL_Rect r, uint32_t color) {
    rect(r.x, r.y, r.w, 1, color);
    rect(r.x, r.y + r.h - 1, r.w, 1, color);
    rect(r.x, r.y, 1, r.h, color);
    rect(r.x + r.w - 1, r.y, 1, r.h, color);
  };
  const bool guide = mode == Mode::Coach;
  box = guide ? SDL_Rect{c.w - 380, c.h - 228, 362, 192}
              : SDL_Rect{(c.w - width) / 2, (c.h - height) / 2, width, height};
  int x = box.x, y = box.y, w = box.w;
  rect(x, y, w, box.h, p.panel);
  frame(box, p.line);
  rect(x + 3, y + 3, w - 6, 28, p.active);
  auto button = [&](int left, int top, int size, const string &s,
                    bool primary = false, bool enabled = true) {
    rect(left, top, size, 28, primary ? p.active : p.panel);
    frame({left, top, size, 28}, primary ? p.accent : p.line);
    c.text(left + (size - c.width(s)) / 2, top + 6, s,
           !enabled  ? p.muted
           : primary ? p.accent
                     : p.text);
  };
  if (guide) {
    if (hint.w)
      frame({hint.x - 1, hint.y - 1, hint.w + 2, hint.h + 2}, p.accent);
    hint = {};
    auto &lesson = chapters[chapter];
    auto &task = lesson.tasks[step];
    c.text(x + 10, y + 9, lesson.name, p.accent, true);
    c.text(x + w - 56, y + 9, to_string(step + 1) + " of 4", p.accent);
    c.text(x + 12, y + 43, task.heading, p.text, true);
    std::istringstream words(task.body);
    string line, word;
    int top = y + 68;
    while (words >> word) {
      if (!line.empty() && c.width(line + " " + word) > w - 24) {
        c.text(x + 12, top, line, p.text);
        top += 19;
        line.clear();
      }
      if (!line.empty())
        line += " ";
      line += word;
    }
    c.text(x + 12, top, line, p.text);
    button(x + 12, y + 152, 80, "Pause");
    button(x + 178, y + 152, 80, "Back", false, step > 0);
    button(x + 266, y + 152, 84, step == 3 ? "Finish" : "Next", true);
    return;
  }
  bool welcome = mode == Mode::Welcome;
  c.text(x + 12, y + 9, welcome ? "Welcome to the mission editor" : "Tutorials",
         p.accent, true);
  drawIcon(c, "Close", x + w - 25, y + 9, p.text);
  rect(x + 12, y + 44, 156, 295, 0x243228);
  c.text(x + 24, y + 60, "DFBHD", 0xf5f5dc, true);
  c.text(x + 24, y + 82, "Mission Editor", 0xf5f5dc);
  int completed = 0;
  for (int i = 0; i < count; i++)
    if (done & (1 << i))
      completed++;
  c.text(x + 24, y + 149,
         to_string(completed) + " of " + to_string(count) + " complete",
         0xdfebcc);
  for (int j = 0; j < 132; j++)
    for (int i = 0; i < 132; i++) {
      uint32_t color = sample ? sample(i - 66, j - 66) : 0x344936;
      if (i % 22 == 0 || j % 22 == 0)
        color = ((color >> 1) & 0x7f7f7f) + 0x0a1008;
      rect(x + 24 + i, y + 195 + j, 1, 1, color);
    }
  frame({x + 24, y + 195, 132, 132}, 0xadc098);
  rect(x + 83, y + 261, 15, 1, 0xfff4c0);
  rect(x + 90, y + 254, 1, 15, 0xfff4c0);
  c.text(x + 184, y + 45, welcome ? "Choose a first task" : "Choose a lesson",
         p.text, true);
  rect(x + 184, y + 70, 404, count * row + 2, p.field);
  frame({x + 184, y + 70, 404, count * row + 2}, p.line);
  for (int i = 0; i < count; i++) {
    int top = y + 71 + i * row;
    auto color = i == selected ? p.accent : p.text;
    if (i == selected)
      rect(x + 185, top, 402, row, p.active);
    drawIcon(c, chapters[i].icon, x + 193, top + 6, color);
    c.text(x + 218, top + 6, chapters[i].name, color);
    if (done & (1 << i))
      drawIcon(c, "Validate", x + 560, top + 6, color);
  }
  for (int i = 0; i < 4; i++) {
    int col = x + 184 + (i % 2) * 202, top = y + 285 + (i / 2) * 24;
    c.text(col, top, to_string(i + 1) + ".", p.accent);
    c.text(col + 20, top, chapters[selected].tasks[i].heading, p.muted);
  }
  rect(x + 12, y + 350, 576, 1, p.line);
  rect(x + 14, y + 365, 16, 16, p.field);
  frame({x + 14, y + 365, 16, 16}, p.line);
  if (again)
    drawIcon(c, "Validate", x + 14, y + 365, p.accent);
  c.text(x + 39, y + 365, "Show on startup", p.text);
  button(x + 346, y + 359, 92, "Close");
  button(x + 446, y + 359, 142,
         step && chapter == selected ? "Resume lesson" : "Start lesson", true);
}
bool Learn::event(const SDL_Event &e, string &notice) {
  if (!visible())
    return false;
  const bool guide = mode == Mode::Coach;
  auto close = [&] {
    mode = Mode::Hidden;
    persist(notice);
  };
  if (e.type == SDL_EVENT_KEY_DOWN && !guide) {
    switch (e.key.key) {
    case SDLK_ESCAPE:
      close();
      break;
    case SDLK_DOWN:
      selected = std::min(count - 1, selected + 1);
      break;
    case SDLK_UP:
      selected = std::max(0, selected - 1);
      break;
    case SDLK_SPACE:
      if (!e.key.repeat)
        again = !again;
      break;
    case SDLK_KP_ENTER:
    case SDLK_RETURN:
      if (!e.key.repeat)
        begin(notice);
      break;
    }
  }
  if (e.type == SDL_EVENT_MOUSE_WHEEL && guide)
    return inside(box, int(e.wheel.mouse_x), int(e.wheel.mouse_y));
  if (e.type != SDL_EVENT_MOUSE_BUTTON_DOWN)
    return !guide;
  int x = int(e.button.x) - box.x, y = int(e.button.y) - box.y;
  if (guide && !inside({0, 0, box.w, box.h}, x, y))
    return false;
  if (e.button.button != SDL_BUTTON_LEFT)
    return true;
  if (guide) {
    if (inside({12, 152, 80, 28}, x, y))
      close();
    else if (inside({178, 152, 80, 28}, x, y))
      advance(-1, notice);
    else if (inside({266, 152, 84, 28}, x, y))
      advance(1, notice);
  } else if (inside({185, 71, 402, count * row}, x, y)) {
    selected = (y - 71) / row;
    if (e.button.clicks == 2)
      begin(notice);
  } else if (inside({446, 359, 142, 28}, x, y))
    begin(notice);
  else if (inside({346, 359, 92, 28}, x, y) ||
           inside({width - 32, 3, 28, 28}, x, y))
    close();
  else if (inside({12, 359, 155, 28}, x, y))
    again = !again;
  return true;
}
