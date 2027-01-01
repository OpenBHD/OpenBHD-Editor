#pragma once
#include "areas.hpp"
#include "atlas.hpp"
#include "routes_ui.hpp"
#include "debugger.hpp"
#include "versions.hpp"
#include "mod_manager.hpp"
#include "cinema.hpp"
#include "navigation.hpp"
#include "weather.hpp"
#include "metrics.hpp"
#include "audio.hpp"
#include "bindings.hpp"
#include "toolbar.hpp"
#include "workspace.hpp"
#include "camera.hpp"
#include "compound.hpp"
#include "events.hpp"
#include "learn.hpp"
#include "model.hpp"
#include "paint.hpp"
#include "profile.hpp"
#include "preview_play.hpp"
#include "scene_tools.hpp"
#include "texture.hpp"
#include "appearance.hpp"
#include "document.hpp"
#include "platform.hpp"
#include "script.hpp"
#include "view.hpp"
#include <algorithm>
#include <cmath>
#include <fstream>
#include <functional>
#include <map>
#include <string>
#include <vector>
namespace fs = std::filesystem;
using std::string;
using std::to_string;
struct Palette {
  uint32_t base, panel, field, text, muted, accent, line, active;
};
constexpr Palette colors[] = {
    {0x191c20, 0x25282d, 0x1b1e22, 0xf2f4f6, 0xb6bbc1, 0xffb649, 0x41454a, 0x493c29},
    {0x141f2a, 0x203040, 0x15202b, 0xf2f4f6, 0xbac6d6, 0x6dccfd, 0x425369, 0x294861},
    {0x1b211c, 0x272e27, 0x1b211c, 0xf2f4f6, 0xc1cbbf, 0xb8d482, 0x475044, 0x39472e},
    {0xffffff, 0xebece9, 0xffffff, 0x161b21, 0x464d53, 0x006a66, 0xc7cdcb, 0xcce5df},
    {0xdddddd, 0xc6c6c6, 0xffffff, 0x000000, 0x252525, 0x000080, 0x888888, 0xb0bdd9},
    {0x292d31, 0x373b40, 0x202326, 0xf1f1ef, 0xb6ccff, 0x9bcaff, 0x646b72, 0x21548c}};
struct Hit {
  SDL_Rect box;
  std::function<void()> click;
};
struct Editor : App {
  editor::Document doc;
  std::unique_ptr<editor::Document> templates;
  bool liveMcp = false;
  Atlas atlas;
  RoutesUI routeEditor;
  void newTexture(const std::string &) override;
  fs::path windowSettings() const override {
    if (liveMcp || prefs.empty()) return {};
    return prefs.parent_path() / (string("windows-") + SDL_GetCurrentVideoDriver() + ".txt");
  }
  bool canRestoreWindows() const override {return loaded() && !liveMcp;}
  void restoreWindow(PaneKind) override;
  size_t generation = 0;
  Paint paint;
  SceneTools sceneTools;
  editor::Compounds compounds;
  Areas areas;
  Debugger debugger;
  Versions versions;
  ModManager modManager;
  Cinema cinema;
  Navigation navigation;
  WeatherPanel weather;
  Metrics metrics;
  WorkspaceDialog workspace;
  bool layoutPending = false;
  void flushLayout();
  PlaySession play;
  bool testing() const override { return play.visible(); }
  bool animating() const override {
    return play.playing() || (modeling && model.playing()) || cinema.playing() || debugger.playing();
  }
  void advance(double seconds = 1. / 60.) override {
    if (play.visible()) play.advance(seconds);
    else if (modeling)
      model.tick();
    else
      debugger.tick();
  }
  void finish() override {
    flushLayout();
    play.close();
    debugger.close();
  }
  bool areaPanel = false, creating = false;
  string newTitle;
  void drawNew();
  bool markerDialog = false, markerPlacing = false, markerReplace = true;
  int markerField = 0;
  editor::Marker marker;
  std::array<string, 4> markerValues;
  string markerError;
  void openMarker();
  void drawMarker();
  void markerInput(const SDL_Event &);
  void armMarker();
  size_t insertMarker(const editor::Marker &, double x, double y, double z);
  void newEvent(const SDL_Event &);
  void loadCampaign(const fs::path &, const string &);
  void ensureScript();
  void blank(const string &);
  void setStarts(int count, double spacing = 1.5);
  const editor::Document &librarySource() const { return templates ? *templates : doc; }
  View view;
  Script script;
  std::unique_ptr<AudioPanel> audio;
  std::unique_ptr<TexturePanel> texture;
  void mediaOpened(const string &, bool) override;
  bool closeMedia() override;
  void shutdown() override {
    audio.reset();
    texture.reset();
  }
  Events events;
  Profile profile;
  CameraTools camera;
  void loadBookmarks();
  void saveBookmark(int slot);
  ModelViewer model;
  bool modeling = false;
  bool modelDirty() const override { return modeling && model.dirty(); }
  void modelFile(const string &path, bool exporting) override;
  void closeModel() override {
    if (modeling) {
      modeling = false;
      model = ModelViewer{};
    }
  }
  bool eventPanel = false, findPanel = false;
  string term;
  int match = 0;
  std::vector<string> recentCommands;
  void runMatch(int);
  std::vector<string> matches;
  void filterCommands();
  void drawFind();
  void findEvent(const SDL_Event &);
  struct MissionPanel {
    bool open = false, review = false, replace = false;
    int field = 0;
    int choice = -1;
    SDL_Rect popup{};
    string values[7], error;
    editor::Review report;
  } missionPanel;
  void openMissionPanel(bool review);
  void drawMissionPanel();
  void missionPanelEvent(const SDL_Event &);
  void stepSetting(int direction);
  int menuBar();
  void menus();
  std::vector<SDL_Rect> menuHeads, menuRows;
  int menuRow = -1;
  void selectMenu(int, bool keyboard);
  bool menuEvent(const SDL_Event &);
  Appearance appearance;
  Palette savedPalette = colors[0];
  string base;
  void playtest();
  std::vector<size_t> group;
  bool boxing = false, searching = false, library = false;
  string query;
  int placing = -1;
  int category = 0, treeMaxScroll = 0;
  bool objectTree = false, revealObject = false, doubleClick = false;
  std::map<std::pair<int, int>, bool> treeBranches;
  void objectList(int y, int bottom);
  void pickGroup();
  void select(int index, bool extend);
  double radius = 4;
  int brushMode = 0;
  bool scripting = false, choosing = false;
  fs::path game, pendingGame;
  string newKind, pickerKind;
  bool levelSite = true;
  void startNew(const string &kind);
  void finishNew(const string &filename) override;
  void beginPicker(const string &kind);
  void campaignFolder(const string &s) override;
  bool expansion = false;
  void campaigns();
  fs::path path, prefs, rememberedGame;
  string source, notice, entry;
  int sel = -1, mode = 0, menu = -1, theme = 0, field = -1, scroll = 0, mx = 0, my = 0,
      width = 0, height = 0;
  bool hasScene = false, list = false, snap = false, drag = false, rotate = false,
       pan = false;
  double startX = 0, startY = 0, ox = 0, oy = 0, oz = 0, heading = 0;
  int downX = 0, downY = 0;
  Bindings bindings;
  Toolbar toolbarConfig;
  Learn learn;
  static constexpr int bar = 66;
  int side = 260, preferredSide = 260, propertyPage = 0;
  bool splitting = false, mapDrag = false, mapMoved = false;
  bool resizing = false, swapSections = false;
  bool panelRight = false, panelHidden = false, panelDetached = false;
  bool docked() const { return !panelHidden && !panelDetached; }
  bool inspectorInput(const SDL_Event &);
  bool gridCollapsed = false, showCollapsed = false, mapShown = false;
  int mapCorner = 0;
  int viewportLeft() const { return !docked() ? 0 : panelRight ? 3 : side; }
  int viewportRight() const { return !docked() ? width : width - (panelRight ? side : 3); }
  int panelOrigin() const { return panelRight && !panelDetached ? width - side + 4 : 0; }
  bool inViewport(int x, int y) const {
    return x >= viewportLeft() && x < viewportRight() && y >= bar && y < height - 27;
  }
  bool inPanel(int x, int y) const {
    return docked() && y >= bar && y < height - 27 &&
           (panelRight ? x >= width - side && x < width : x >= 0 && x < side);
  }
  bool onPanelGrip(int x, int y) const {
    return inPanel(x,y) && (panelRight ? x < width - side + 7 : x >= side - 7);
  }
  void showPanel() {
    if (panelHidden) {
      panelHidden = false;
      writeLayout();
    }
  }
  int gridIndex = 3, snapIndex = 2;
  static constexpr int grids[] = {1, 2, 5, 10, 20, 50, 100, 200, 500};
  static constexpr double snaps[] = {.25, .5, 1, 2, 5, 10, 20, 50, 100};
  double snapped(double n) const {
    return snap ? std::round(n / snaps[snapIndex]) * snaps[snapIndex] : n;
  }
  double copyX = 0, copyY = 0;
  void loadSettings(bool welcome);
  void readLayout();
  void writeLayout();
  void sidebar(int bottom);
  void frame(int x, int y, int w, int h, bool inset);
  bool classic() const { return theme == 4 || theme == 5; }
  void editProperty(double);
  void changePage(int);
  void toolbar();
  struct Hint {
    SDL_Rect box;
    string name;
  };
  std::vector<Hint> hints;
  string hover;
  std::vector<Hit> hits;
  Palette p = colors[0];
  Canvas *c = nullptr;
  bool loaded() const { return !doc.bytes().empty(); }
  bool selected() const { return sel >= 0 && size_t(sel) < doc.objects().size(); }
  const editor::Object &object() const { return doc.objects().at(sel); }
  void draw(Canvas &) override;
  void event(const SDL_Event &) override;
  void action(string);
  void title();
  void focus();
  void reset();
  bool dirty() const override {
    return modManager.dirty() || navigation.dirty() || cinema.dirty() || (areaPanel && areas.dirty()) || compounds.dirty() ||
           (eventPanel && events.dirty()) || view.landDirty() || doc.dirty() ||
           script.dirty() || (field >= 0 && !entry.empty());
  }
  bool save() override;
  void opened(const string &) override;
  bool savedAs(const string &) override;
  void applyField();
  void rect(int x, int y, int w, int h, uint32_t color) {
    const int a = std::clamp(x, 0, c->w), b = std::clamp(x + w, 0, c->w);
    if (a >= b)
      return;
    for (int j = std::max(y, 0); j < std::min(c->h, y + h); ++j)
      std::fill_n(c->pixels.begin() + size_t(j) * c->w + a, b - a, color);
  }
  void label(int x, int y, string s, uint32_t color, bool bold = false, int limit = 0) {
    if (limit && c->width(s, bold) > limit) {
      while (!s.empty() && c->width(s + "...", bold) > limit) {
        size_t i = s.size() - 1;
        while (i && (s[i] & 0xc0) == 0x80)
          --i;
        s.resize(i);
      }
      s += "...";
    }
    c->text(x, y, s, color, bold);
  }
  void button(int x, int y, int w, int h, string s, string cmd, bool active = false,
              bool enabled = true, bool flat = false);
};
