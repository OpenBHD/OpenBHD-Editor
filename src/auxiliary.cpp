#include "auxiliary.hpp"
#include "icons.hpp"
#include "interface.hpp"
#include "land.hpp"

namespace {
bool selectionBlocked(const Editor &);
}

// Keep the renderer's depth, navigation and hit tests local to this window.
// Share the mission and terrain, including edits made after the window opened.
class AuxiliaryView final : public AuxiliaryPane {
  Editor &editor;
  View view;
  CameraTools camera;
  uint64_t revision = 0;
  int drag = 0, x = 0, y = 0;
  static constexpr int bar = 36;
  struct Tool {
    SDL_Rect box;
    string action;
  };
  std::vector<Tool> tools;

  void sync() {
    auto &main = editor.view;
    uint64_t next = main.land ? main.land->revision : 0;
    if (main.data != view.data || main.land != view.land || revision != next) {
      view.cached = false;
      view.sampleStep = 0;
    }
    revision = next;
    view.data = main.data;
    view.land = main.land;
    view.water = main.water;
    view.spacing = main.spacing;
    view.routeLines = main.routeLines;
    view.groundMaterial = main.groundMaterial;
    view.setAtmosphere(main.atmosphere);
    std::copy_n(main.show, 4, view.show);
  }
  void focus() {
    if (!editor.selected())
      return;
    const auto &obj = editor.doc.objects()[editor.sel];
    view.focus(obj.x, obj.y, obj.z);
  }
  void command(const string &cmd) {
    if (cmd == "Focus")
      focus();
    else if (cmd == "Top View" || cmd == "3D View")
      view.top = cmd == "Top View";
    else if (cmd == "Grid")
      view.grid = !view.grid;
    else if (cmd == "Wireframe")
      view.wire = !view.wire;
    else if (cmd == "Markers")
      view.markers = !view.markers;
    else if (cmd == "Minimap")
      view.minimap = !view.minimap;
    else
      camera.action(cmd, view);
  }

public:
  const bool mapWindow;
  PaneKind kind() const override {return mapWindow ? PaneKind::Map : PaneKind::Camera;}
  AuxiliaryView(Editor &e, bool top) : editor(e), mapWindow(top) {
    auto &main = editor.view;
    view.focus(main.x, main.y, main.z);
    view.distance = main.distance;
    view.pitch = main.pitch;
    view.yaw = main.yaw;
    view.grid = main.grid;
    view.markers = main.markers;
    view.top = top;
    sync();
  }

  void draw(Canvas &c) override {
    sync();
    auto &p = editor.savedPalette;
    auto fill = [&](int x, int y, int w, int h, uint32_t color) {
      for (int j = y; j < std::min(y + h, c.h); ++j)
        if (j >= 0 && x >= 0 && x < c.w)
          std::fill_n(c.pixels.begin() + size_t(j) * c.w + x, std::min(w, c.w - x),
                      color);
    };
    fill(0, 0, c.w, bar, p.panel);
    fill(0, bar - 1, c.w, 1, p.line);
    tools.clear();
    int pos = 6;
    auto tool = [&](string text, string action, bool checked) {
      int width = c.width(text) + 35;
      if (pos + width > c.w)
        return;
      fill(pos, 4, width, 27, checked ? p.accent : p.line);
      fill(pos + 1, 5, width - 2, 25, checked ? p.active : p.field);
      auto ink = checked ? p.accent : p.text;
      drawIcon(c, action, pos + 7, 10, ink);
      c.text(pos + 28, 10, text, ink);
      tools.push_back({{pos, 4, width, 27}, action});
      pos += width + 4;
    };
    tool("Map", "Top View", view.top);
    tool("3D", "3D View", !view.top);
    tool("Focus", "Focus", false);
    tool("Grid", "Grid", view.grid);
    tool("Markers", "Markers", view.markers);
    tool("Wireframe", "Wireframe", view.wire);
    view.draw(c, 0, bar, c.w, c.h - bar - 24, editor.doc, editor.sel);
    fill(0, c.h - 24, c.w, 24, p.panel);
    fill(0, c.h - 24, c.w, 1, p.line);
    c.text(8, c.h - 20,
           c.w >= 660
               ? "Left click to select     Right drag to orbit     Middle drag to "
                 "pan     Wheel to zoom"
               : "Select with left click     Middle drag to pan     Wheel to zoom",
           p.muted);
  }

  void event(const SDL_Event &e) override {
    if (e.type == SDL_EVENT_WINDOW_FOCUS_LOST || e.type == SDL_EVENT_MOUSE_BUTTON_UP)
      drag = 0;
    else if (e.type == SDL_EVENT_KEY_DOWN)
      command(editor.bindings.command(e.key, view, camera));
    else if (e.type == SDL_EVENT_MOUSE_WHEEL)
      view.distance = std::clamp(view.distance * std::pow(.85, e.wheel.y), 3., 500.);
    else if (e.type == SDL_EVENT_MOUSE_BUTTON_DOWN) {
      x = int(e.button.x);
      y = int(e.button.y);
      if (y < bar) {
        SDL_Point point{x, y};
        if (e.button.button == SDL_BUTTON_LEFT)
          for (const auto &tool : tools)
            if (SDL_PointInRect(&point, &tool.box))
              command(tool.action);
        return;
      }
      if (y >= bar + view.h)
        return;
      if (e.button.button == SDL_BUTTON_MIDDLE || e.button.button == SDL_BUTTON_RIGHT) {
        drag = e.button.button;
        return;
      }
      if (e.button.button != SDL_BUTTON_LEFT)
        return;
      if (view.inMap(x, y)) {
        auto point = view.point(x, y);
        view.focus(point.first, point.second, view.ground(point.first, point.second));
        return;
      }
      if (selectionBlocked(editor))
        return;
      int id = view.pick(x, y);
      if (id >= 0 && size_t(id) < editor.doc.objects().size()) {
        editor.applyField();
        editor.select(id, (SDL_GetModState() & SDL_KMOD_CTRL) != 0);
        editor.list = false;
        editor.title();
        if (e.button.clicks >= 2)
          focus();
        redraw();
      }
    } else if (drag && e.type == SDL_EVENT_MOUSE_MOTION) {
      int nx = int(e.motion.x), ny = int(e.motion.y);
      if (drag == SDL_BUTTON_RIGHT) {
        view.top = false;
        view.yaw += e.motion.xrel * .35 * editor.bindings.look();
        view.pitch = std::clamp(
            view.pitch + e.motion.yrel * .3 * editor.bindings.look(), 3., 89.);
      } else {
        auto before = view.point(x, y), after = view.point(nx, ny);
        view.x += before.first - after.first;
        view.y += before.second - after.second;
      }
      x = nx;
      y = ny;
    }
  }
};

std::unique_ptr<AuxiliaryPane> makeCameraPane(Editor &editor, bool top) {
  return std::make_unique<AuxiliaryView>(editor, top);
}
void openSceneWindow(Editor &editor, bool top) {
  if (!editor.loaded())
    throw std::runtime_error("Open a mission first");
  openAuxiliary(top?"OpenBHD Map":"OpenBHD Camera", makeCameraPane(editor, top));
}

namespace {
bool selectionBlocked(const Editor &e) {
  return !e.loaded() || e.menu >= 0 || e.atlas.visible() || e.routeEditor.visible() || e.modManager.visible() || e.workspace.visible || e.missionPanel.open ||
         e.navigation.visible() || e.cinema.visible() || e.versions.visible() ||
         e.debugger.visible() || e.markerDialog || e.creating || e.areaPanel ||
         e.toolbarConfig.visible() || e.bindings.visible() || e.audio || e.texture ||
         e.modeling || e.findPanel || e.profile.running() || e.eventPanel ||
         e.appearance.visible() || e.scripting || e.choosing || e.learn.visible() ||
         e.weather.visible() || e.drag || e.boxing || e.splitting || e.resizing;
}

// The main editor owns all document, selection and input state. Only the
// raster target and hit lists switch while painting the tool window.
class InspectorPane final : public AuxiliaryPane {
  Editor &editor;
  std::vector<Hit> hits;
  std::vector<Editor::Hint> hints;
  struct Target {
    InspectorPane &pane;
    Canvas *previous;
    int width;
    Palette colors;
    Target(InspectorPane &pane, Canvas &target)
        : pane(pane), previous(pane.editor.c), width(pane.editor.side),
          colors(pane.editor.p) {
      auto &e = pane.editor;
      e.c = &target;
      e.side = target.w + 4;
      e.p = e.savedPalette;
      e.hits.swap(pane.hits);
      e.hints.swap(pane.hints);
    }
    ~Target() {
      auto &e = pane.editor;
      e.hits.swap(pane.hits);
      e.hints.swap(pane.hints);
      e.c = previous;
      e.side = width;
      e.p = colors;
    }
  };

public:
  explicit InspectorPane(Editor &e) : editor(e) { editor.panelDetached = true; }
  ~InspectorPane() override { editor.panelDetached = false; }
  bool inspector() const override { return true; }
  bool editing() const override { return editor.searching || editor.field >= 0; }
  void draw(Canvas &canvas) override {
    auto &p = editor.savedPalette;
    std::fill(canvas.pixels.begin(), canvas.pixels.end(), p.panel);
    hits.clear();
    hints.clear();
    if (selectionBlocked(editor)) {
      canvas.text(12, 15, "Finish the active tool in the editor.", p.muted);
      return;
    }
    Target target(*this, canvas);
    editor.sidebar(canvas.h - 24);
    editor.rect(0, canvas.h - 24, canvas.w, 1, p.line);
    editor.label(10, canvas.h - 20,
                 editing() ? "Enter to apply     Esc to cancel"
                           : "Ctrl+W to dock tools",
                 p.muted);
  }
  void event(const SDL_Event &e) override {
    if (selectionBlocked(editor))
      return;
    if (e.type == SDL_EVENT_MOUSE_BUTTON_DOWN && e.button.button == SDL_BUTTON_LEFT) {
      editor.applyField();
      editor.searching = false;
      SDL_Point point{int(e.button.x), int(e.button.y)};
      editor.doubleClick = e.button.clicks == 2;
      editor.my = point.y;
      for (auto it = hits.rbegin(); it != hits.rend(); ++it)
        if (SDL_PointInRect(&point, &it->box)) {
          it->click();
          break;
        }
    } else if (e.type == SDL_EVENT_MOUSE_WHEEL && editor.list) {
      editor.scroll =
          std::clamp(editor.scroll - int(e.wheel.y * 4), 0, editor.treeMaxScroll);
    } else if (!editor.inspectorInput(e)) {
      if (e.type != SDL_EVENT_KEY_DOWN)
        return;
      if (e.key.mod & SDL_KMOD_CTRL) {
        if (e.key.key == SDLK_F)
          editor.action("Find");
        else if (e.key.key == SDLK_Z)
          editor.action("Undo");
        else if (e.key.key == SDLK_Y)
          editor.action("Redo");
        else
          return;
      } else
        return;
    }
    editor.title();
    redraw();
  }
};
} // namespace

std::unique_ptr<AuxiliaryPane> makeInspectorPane(Editor &editor) {
  if (editor.panelDetached)
    throw std::runtime_error("Inspector already open");
  return std::make_unique<InspectorPane>(editor);
}
void toggleInspectorWindow(Editor &editor) {
  if (editor.panelDetached) {
    closeAuxiliary(PaneKind::Tools);
    return;
  }
  if (!editor.loaded())
    throw std::runtime_error("Open a mission first");
  editor.applyField();
  editor.showPanel();
  openAuxiliary("OpenBHD Tools", makeInspectorPane(editor));
}

void Editor::restoreWindow(PaneKind kind) {
  if (kind == PaneKind::Tools) {
    if (!panelHidden && !panelDetached) toggleInspectorWindow(*this);
  } else openSceneWindow(*this,kind==PaneKind::Map);
}
