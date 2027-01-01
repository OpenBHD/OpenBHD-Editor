#include "atomic.hpp"
#include "auxiliary.hpp"
#include "campaign.hpp"
#include "interface.hpp"
#include "renderer.hpp"
void Editor::modelFile(const string &path, bool exporting) {
  auto file = fs::u8path(path);
  if (exporting) {
    if (file.extension().empty())
      file += ".obj";
    model.exportObj(file);
  } else {
    if (atlas.visible() || routeEditor.visible() || workspace.visible || modManager.visible() || missionPanel.open || navigation.visible() || cinema.visible() || versions.visible() || debugger.visible() || markerDialog ||
        creating || areaPanel || toolbarConfig.visible() || bindings.visible() || audio || texture)
      throw std::runtime_error("Close the current tool before importing a model");
    model.importFile(file);
    modeling = true;
  }
}
void Editor::focus() {
  if (selected()) {
    auto &o = object();
    view.focus(o.x, o.y, o.z);
  }
}
void Editor::title() {
  setTitle((dirty() ? "* " : "") + source + "   |   OpenBHD Mission Editor");
}
void Editor::reset() {
  play.close();
  view.mapCorner = mapCorner;
  view.minimap = mapShown;
  suspendAuxiliary();
  atlas.close();
  routeEditor = {};
  ++generation;
  missionPanel = {};
  areaPanel = creating = false;
  areas = Areas{};
  markerDialog = markerPlacing = false;
  paint = Paint{};
  sceneTools = SceneTools{};
  if (!liveMcp && game != rememberedGame && !game.empty() && !prefs.empty() &&
      hasScene && !base.empty()) {
    try {
      writeAtomic(prefs.parent_path() / "campaign-root.txt", game.u8string());
      rememberedGame = game;
    } catch (
        const std::exception &) { /* A read-only profile can still open a campaign. */
    }
  }
  weather=WeatherPanel{};
  versions.close();
  modManager.close();
  debugger.close();
  profile = Profile{};
  events = Events{};
  eventPanel = findPanel = false;
  camera = CameraTools{};
  model = ModelViewer{};
  modeling = false;
  group.clear();
  query.clear();
  placing = -1;
  boxing = library = searching = false;
  category = treeMaxScroll = 0;
  revealObject = doubleClick = false;
  treeBranches.clear();
  brushMode = 0;
  script = Script{};
  scripting = choosing = false;
  entry.clear();
  sel = doc.objects().empty() ? -1 : 0;
  for (size_t i = 0; i < doc.objects().size(); ++i)
    if (doc.objects()[i].type == 6001) {
      sel = int(i);
      break;
    }
  menu = field = -1;
  scroll = mode = 0;
  drag = rotate = pan = list = false;
  notice.clear();
  mapDrag = false;
  loadBookmarks();
  focus();
}
namespace {
bool installed(const fs::path &dir) {
  std::error_code ec;
  return !dir.empty() && fs::is_regular_file(dir / "resource.pff", ec) &&
         fs::is_regular_file(dir / "localres.pff", ec);
}
}

void Editor::beginPicker(const string &kind) {
  if (dirty())
    throw std::runtime_error("Save the current project before changing terrain.");
  pickerKind = kind;
  if (installed(game))
    campaignFolder(game.u8string());
  else
    requestCampaign();
}

void Editor::campaignFolder(const string &s) {
  menu = -1;
  auto folder = fs::weakly_canonical(fs::absolute(fs::u8path(s)));
  if (!installed(folder))
    throw std::runtime_error("Select the Black Hawk Down folder containing resource.pff and localres.pff.");
  // Selecting a folder should also work when the user cancels the campaign
  // list and opens a separate BMS instead. Never rebind an active project.
  if (!loaded()) {
    game = folder;
    if (!prefs.empty() && !liveMcp && game != rememberedGame) {
      try {
        writeAtomic(prefs.parent_path() / "campaign-root.txt", game.u8string());
        rememberedGame = game;
      } catch (const std::exception &ex) {
        notice = string("Game folder selected for this session only. ") + ex.what();
      }
    }
  }
  if (pickerKind == "Attach" && !path.empty() && !hasScene) {
    auto previous = game;
    game = folder;
    try {
      opened(path.u8string());
    } catch (...) {
      game = previous;
      throw;
    }
    return;
  }
  pendingGame = folder;
  expansion = fs::is_regular_file(folder / "EXP1.PFF");
  choosing = true;
}

void Editor::opened(const string &s) {
  auto file = fs::u8path(s);
  if (fs::is_directory(file)) {
    pickerKind = loaded() && !hasScene ? "Attach" : "Campaign";
    return campaignFolder(s);
  }
  editor::Document next;
  std::unique_ptr<editor::Document> assets;
  next.load(file);
  View scene;
  auto cache = file;
  cache.replace_extension(".scene");
  bool found = fs::is_regular_file(cache);
  if (found)
    scene.load(cache);
  auto root = game;
  auto parent = fs::absolute(file).parent_path();
  // A loose mission may live in the game folder or a nested mod folder.
  for (int level = 0; !installed(root) && level < 3; ++level) {
    if (installed(parent))
      root = parent;
    parent = parent.parent_path();
  }
  string code;
  {
    auto meta = file;
    meta += ".base";
    char data[5] = {};
    auto status = fs::symlink_status(meta);
    if (fs::exists(status)) {
      if (!fs::is_regular_file(status) || fs::file_size(meta) != 4 ||
          !std::ifstream(meta, std::ios::binary).read(data, 4))
        throw std::runtime_error("Damaged .bms.base file. Restore the four-character campaign code.");
      editor::Document original;
      code.assign(data, 4);
      if (code.find_first_not_of("0123456789", 2) != string::npos ||
          (code.substr(0, 2) != "BH" && code.substr(0, 2) != "TS"))
        throw std::runtime_error("Invalid campaign base record");
      if (!found && installed(root))
        found = importCampaign(root, code, original, scene);
      if (!original.bytes().empty())
        assets = std::make_unique<editor::Document>(std::move(original));
    }
  }
  if (!found && code.empty() && installed(root)) {
    editor::Document library;
    code = importLooseScene(root, next, library, scene);
    if (!code.empty()) {
      assets = std::make_unique<editor::Document>(std::move(library));
      found = true;
    }
  }
  scene.loadLand(file);
  editor::Compounds assetsOnDisk;
  assetsOnDisk.load(file);
  Cinema film;
  film.load(file, next.events());
  navigation.load(file);
  cinema = std::move(film);
  compounds = std::move(assetsOnDisk);
  doc = std::move(next);
  templates = std::move(assets);
  const Workspace layout(*this);
  view = std::move(scene);
  layout.apply(*this);
  path = file;
  source = path.filename().u8string();
  base = code;
  hasScene = found;
  if (found && !code.empty())
    game = root;
  reset();
  title();
  if (!found) {
    view.top = view.markers = view.routeLines = true;
    view.show[2] = true;
    view.distance = 180;
    notice = installed(root) ? "Terrain not found in this installation. Showing mission markers."
                             : "Select your BHD folder to load terrain and models.";
  }
}
bool Editor::savedAs(const string &s) {
  auto file = fs::u8path(s);
  if (!file.has_extension())
    file += ".bms";
  if (file != path && fs::exists(fs::symlink_status(fs::path(file).replace_extension(".ain"))))throw std::runtime_error("Navigation already exists. Choose a new name.");
  if (file != path && fs::exists(fs::path(file).replace_extension(".cine")))
    throw std::runtime_error("Cinematic file already exists. Choose a new name.");
  if (file != path && fs::exists(fs::path(file).replace_extension(".compounds")))
    throw std::runtime_error("Compound library already exists. Choose a new name.");
  if (file != path && fs::exists(fs::path(file).replace_extension(".land")))
    throw std::runtime_error("A terrain file already exists. Choose another name.");
  if (script.dirty() && !path.empty() && file != path)
    throw std::runtime_error(
        "Save script changes before changing the mission filename");
  SaveBatch batch;
  if (script.dirty() && !path.empty())
    script.save(&batch);
  if (!base.empty() && path != file) {
    auto wac = file;
    wac.replace_extension(".wac");
    auto meta = file;
    meta += ".base";
    if (fs::exists(meta) || fs::exists(wac))
      throw std::runtime_error(
          "A script or base record already exists. Use a new mission name.");
    string content;
    if (path.empty())
      content = script.loaded() ? script.content() : campaignScript(game, base);
    else {
      auto from = path;
      from.replace_extension(".wac");
      if (fs::exists(from)) {
        if (!fs::is_regular_file(from) || fs::file_size(from) > 1024 * 1024)
          throw std::runtime_error("Unsupported script");
        std::ifstream input(from, std::ios::binary);
        content.resize(fs::file_size(from));
        if (!input.read(content.data(), content.size()))
          throw std::runtime_error("Cannot read mission script");
      }
    }
    writeAtomic(meta, base, &batch);
    if (!content.empty())
      writeAtomic(wac, content, &batch);
  }
  view.saveLand(file, &batch);
  compounds.save(file, &batch);
  cinema.save(file, doc.events(), &batch);
  navigation.save(file, &batch);
  if (path != file || doc.dirty() || !fs::exists(file))
    doc.save(file, &batch);
  batch.commit();
  script = Script{};
  scripting = false;
  path = file;
  source = file.filename().u8string();
  notice = "Saved " + source;
  title();
  return true;
}
bool Editor::save() {
  if (modManager.dirty())
    modManager.save();
  if (areaPanel && !areas.commitPending())
    return false;
  if (eventPanel && !events.commitPending())
    return false;
  if (!loaded())
    return false;
  if (field >= 0)
    applyField();
  if (!navigation.dirty() && !cinema.dirty() && !compounds.dirty() && !doc.dirty() && !view.landDirty() &&
      !path.empty() && fs::is_regular_file(path)) {
    if (script.dirty())
      script.save();
    return true;
  }
  if (path.empty()) {
    requestSaveAs();
    return false;
  }
  return savedAs(path.u8string());
}
void Editor::applyField() {
  if (field < 0)
    return;
  if (!entry.empty() && selected()) {
    size_t n = 0;
    double v = std::stod(entry, &n);
    if (n != entry.size() || !std::isfinite(v))
      throw std::runtime_error("Enter a number");
    auto o = object();
    if (field >= 4)
      editProperty(v);
    else
      doc.edit(sel, field == 0 ? v : o.x, field == 1 ? v : o.y, field == 2 ? v : o.z,
               field == 3 ? v : o.heading);
  }
  field = -1;
  entry.clear();
  title();
}
void Editor::action(string s) {
  notice.clear();
  if (s.compare(0, 4, "menu") == 0) {
    int i = SDL_atoi(s.c_str() + 4);
    selectMenu(menu == i ? -1 : i, false);
    return;
  }
  menu = -1;
  int i = 0;
  for (string name : {"Graphite", "Maritime", "Woodland", "Limestone", "Classic light",
                      "Classic dark"}) {
    if (s == name) {
      if (theme == i)
        return;
      theme = i;
      savedPalette = colors[theme];
      if (!prefs.empty()) {
        try {
          writeAtomic(prefs, std::to_string(theme));
        } catch (const std::exception &ex) {
          notice = string("Theme changed for this session only. ") + ex.what();
        }
      }
      return;
    }
    ++i;
  }
  if (preview::valid(s)) {
    preview::change(s);
    if (!prefs.empty()) {
      try {
        writeAtomic(prefs.parent_path() / "renderer.txt", s);
      } catch (const std::exception &ex) {
        notice = string("Renderer changed for this session only. ") + ex.what();
      }
    }
    return;
  }
  if (s == "Customize...") {
    appearance.open(theme, savedPalette, prefs);
    return;
  }
  if (s == "New texture") return requestNewTexture();
  if (s == "Animation editor") {
    model.create();
    model.animate();
    modeling = true;
    return;
  }
  if (s == "Find command" || s == "Command palette") {
    hits.clear();
    term.clear();
    match = 0;
    findPanel = true;
    filterCommands();
    return;
  }
  if (s == "New model") {model.create();modeling=true;return;}
  if (s == "Import model")
    return requestModel(false);
  if (s == "Sound editor" || s == "Texture editor")
    return requestMedia(s == "Sound editor");
  if (s == "Select BHD folder") {
    pickerKind = "Attach";
    return requestCampaign();
  }
  if (s == "Campaign") {
    if (dirty()) {
      pickerKind = s;
      return requestCampaign();
    }
    return beginPicker(s);
  }
  if (s.rfind("load:", 0) == 0) {
    auto kind = pickerKind;
    loadCampaign(pendingGame, s.substr(5));
    title();
    if (kind.rfind("New", 0) == 0)
      startNew(kind);
    return;
  }
  if (s == "New" || s == "New mission" || s == "New map" || s == "New mod")
    return startNew(s);
  if (s == "Open")
    return requestOpen();
  if (s == "Exit")
    return requestQuit();
  if (s == "Customize layout")
    return workspace.open(*this);
  if (s == "Customize toolbar")
    return toolbarConfig.open();
  if (s == "Controls")
    return bindings.open();
  if (s == "Welcome" || s == "Tutorials")
    return learn.open(s == "Welcome");
  if (s == "Pop out tools")
    return toggleInspectorWindow(*this);
  if (s == "Reset layout")
    closeAuxiliary();
  else if (panelDetached && (s == "Toggle side panel" || s == "Move tools to other side"))
    closeAuxiliary(PaneKind::Tools);
  if (s == "Move minimap") {
    view.mapCorner = mapCorner = (mapCorner + 1) % 4;
    view.minimap = mapShown = true;
    return writeLayout();
  }
  if (s == "Toggle side panel" || s == "Move tools to other side") {
    applyField();
    searching = resizing = splitting = boxing = false;
    if (s == "Toggle side panel")
      panelHidden = !panelHidden;
    else {
      panelRight = !panelRight;
      panelHidden = false;
    }
    return writeLayout();
  }
  if (s == "Reset layout" || s == "Swap Grid and Show") {
    if (s == "Reset layout") {
      view.splitRatio = .5;
      view.split = view.dual = view.reverse = view.horizontal = false;
      view.miniSize = 180;
      preferredSide = 260;
      swapSections = panelRight = panelHidden = false;
      gridCollapsed = showCollapsed = false;
      view.mapCorner = mapCorner = 0;
      view.minimap = mapShown = false;
      resizing = splitting = false;
    } else
      swapSections = !swapSections;
    return writeLayout();
  }
  if (s == "Object fields" || s == "Behavior fields")
    return changePage(s == "Behavior fields");
  if (!loaded())
    return;
  if (s == "Map editor" || s == "Heatmaps")
    return atlas.open(*this, s == "Heatmaps");
  if (s == "Waypoints") return routeEditor.open(*this);
  if (s == "Route lines") {view.routeLines=!view.routeLines;return;}
  if (s == "Pop out map" || s == "Pop out camera")
    return openSceneWindow(*this, s == "Pop out map");
  if (s == "Close second window" || s == "Dock all windows")
    return closeAuxiliary();
  if (s == "Place marker")
    return openMarker();
  if (s == "Scene tools") {
    paint = Paint{};
    sceneTools.open(*this);
    return;
  }
  if(s=="Graphics and weather")return weather.open(view,game,doc);
  if(s=="Navigation")return navigation.open(view,doc);
  if(s=="Dialogue"){cinema.open(view,doc.events(),path);cinema.dialogue();return;}
  if (s == "Cinematics")
    return cinema.open(view, doc.events(), path);
  if (s == "Mod manager")
    return modManager.open(*this);
  if (s == "Local history") {
    versions.open(prefs, path, dirty());
    return;
  }
  if (s == "Mission debugger") {
    if (game.empty() || base.empty())
      throw std::runtime_error("Open a campaign map or campaign copy first");
    debugger.open(*this);
    return;
  }
  if (s == "Areas") {
    areas.open(doc, view);
    areaPanel = true;
    return;
  }
  if (s == "General information" || s == "Validate mission")
    return openMissionPanel(s == "Validate mission");
  if (s == "Solo start")
    return setStarts(1);
  for (int n = 2; n <= 4; ++n)
    if (s == to_string(n) + " player starts")
      return setStarts(n);
  if (s == "Events") {
    events.open(doc);
    eventPanel = true;
    return;
  }
  camera.action(s, view);
  for (int i=1;i<=3;++i) {
    if (s=="Save position "+to_string(i))
      return saveBookmark(i);
    if (s=="Recall position "+to_string(i) && !camera.saved(i))
      notice="Save this camera position first";
  }
  if (s == "Model viewer" && selected()) {
    model.open(view, doc, sel);
    modeling = true;
    return;
  }
  if (s == "Benchmark") {
    profile.open(*this);
    return;
  }
  if (s == "Play in viewport" || s == "Play fullscreen")
    return play.open(*this, s == "Play fullscreen");
  if (s == "Playtest")
    return playtest();
  if (s == "Save") {
    save();
    return;
  }
  if (s == "Save as")
    return requestSaveAs();
  if (s == "Script") {
    ensureScript();
    scripting = true;
    script.theme = theme;
    return;
  }
  if (s == "Swap cameras")
    return view.swapCameras();
  if (s == "Dual cameras" || s == "Reverse panes") {
    const bool wasDual = view.split && view.dual;
    view.split = true;
    if (s == "Dual cameras")
      view.dual = !wasDual;
    else
      view.reverse = !view.reverse;
    return writeLayout();
  }
  if (s == "Split horizontally" || s == "Split vertically") {
    view.split = true;
    view.horizontal = s == "Split horizontally";
  }
  if (s == "Single view")
    view.split = false;
  if (s == "Split view")
    view.split = !view.split;
  if (s == "Split view" || s == "Single view" || s == "Split horizontally" || s == "Split vertically")
    return writeLayout();
  if (s == "Minimap") {
    mapShown = view.minimap = !view.minimap;
    writeLayout();
  }
  int layer = 0;
  for (string name : {"Vehicles", "Buildings", "Mission markers", "People"}) {
    if (name == s)
      view.show[layer] = !view.show[layer];
    ++layer;
  }
  if (s == "Grid")
    view.grid = !view.grid;
  if (s == "Snap") {
    snap = !snap;
    writeLayout();
  }
  if (s == "Wireframe")
    view.wire = !view.wire;
  if (s == "Markers")
    view.markers = !view.markers;
  if (s == "Top View" || s == "3D View")
    view.top = s == "Top View";
  searching = false;
  if (s == "Find" || s == "Library" || s == "Objects" || s == "Info")
    showPanel();
  if (s == "Find" || s == "Library" || s == "Objects") {
    category = 0;
    treeBranches.clear();
    revealObject = s == "Objects";
    library = s == "Library";
    query.clear();
    scroll = 0;
    list = true;
    searching = s == "Find";
    placing = -1;
    if (s != "Objects")
      return;
  }
  if (s == "Terrain brush") {
    if (hasScene) {
      sceneTools.close();
      paint.open(view);
      brushMode = 0;
      placing = -1;
    } else
      notice = "Open a campaign map to paint terrain";
    return;
  }
  if (s == "Raise" || s == "Lower") {
    if (!hasScene)
      return;
    brushMode = s == "Raise" ? 1 : -1;
    notice = "Click terrain to sculpt. Use brackets to resize the brush. Esc "
             "finishes.";
    return;
  }
  if (s == "Undo terrain") {
    view.undoLand();
    title();
    return;
  }
  if (s == "Redo terrain") {
    view.redoLand();
    title();
    return;
  }
  if (s == "Water +0.5" || s == "Water -0.5") {
    if (hasScene)
      view.setWater(view.water + (s == "Water +0.5" ? .5 : -.5));
    title();
    return;
  }
  if (s == "Objects") {
    list = true;
    scroll = 0;
  }
  if (s == "Info")
    list = false;
  if (s == "Select" || s == "Move" || s == "Rotate" || s == "Height") {
    brushMode = 0;
    placing = -1;
  }
  if (s == "Select")
    mode = 0;
  if (s == "Move")
    mode = 1;
  if (s == "Rotate")
    mode = 2;
  if (s == "Height")
    mode = 3;
  if (s.compare(0, 3, "row") == 0) {
    int row = std::stoi(s.substr(3));
    if (library) {
      placing = row;
      notice = "Click terrain to place a copy. Esc cancels.";
      return;
    }
    select(row, (SDL_GetModState() & SDL_KMOD_CTRL) != 0);
    focus();
  }
  if (s == "Undo" || s == "Redo" || s == "Delete")
    placing = -1;
  if (s == "Undo" || s == "Redo")
    group.clear();
  if (s == "Undo" && doc.canUndo())
    doc.undo();
  if (s == "Redo" && doc.canRedo())
    doc.redo();
  if ((s == "Paste" || s == "Paste at view center") && doc.canPaste()) {
    group = s == "Paste"
                ? doc.pasteGroup()
                : doc.pasteGroup(snapped(view.x) - copyX, snapped(view.y) - copyY);
    sel = int(group.front());
    focus();
  }
  if (selected()) {
    auto rows = group.empty() ? std::vector<size_t>{size_t(sel)} : group;
    if (s == "Focus")
      focus();
    if (s == "Copy") {
      doc.copy(rows);
      copyX = copyY = 0;
      for (auto i : rows) {
        copyX += doc.objects()[i].x;
        copyY += doc.objects()[i].y;
      }
      copyX /= rows.size();
      copyY /= rows.size();
      notice = "Copied selection";
    }
    if (s == "Duplicate") {
      group = doc.duplicate(rows);
      sel = int(group.front());
      focus();
    }
    if (s == "Delete") {
      doc.erase(rows);
      group.clear();
      notice = "Deleted object. Check script references. Ctrl+Z restores it.";
    }
    if (s == "Ground" && hasScene) {
      auto o = object();
      doc.edit(sel, o.x, o.y, view.ground(o.x, o.y), o.heading);
    }
  }
  sel = std::min(sel, int(doc.objects().size()) - 1);
  title();
}
bool Editor::inspectorInput(const SDL_Event &e) {
  if (searching && e.type == SDL_EVENT_TEXT_INPUT) {
    string text = e.text.text;
    if (text.size() <= 48 - std::min<size_t>(query.size(), 48))
      query += text;
    treeBranches.clear();
    scroll = 0;
    return true;
  }
  if (e.type == SDL_EVENT_TEXT_INPUT && field >= 0) {
    for (char ch : string(e.text.text))
      if (entry.size() < 12 && string("0123456789.-").find(ch) != string::npos)
        entry += ch;
    return true;
  }
  if (e.type == SDL_EVENT_KEY_DOWN) {
    auto key = e.key.key;
    if (searching) {
      if (key == SDLK_BACKSPACE && !query.empty()) {
        treeBranches.clear();
        size_t n = query.size() - 1;
        while (n && (query[n] & 0xc0) == 0x80)
          --n;
        query.resize(n);
      }
      if (key == SDLK_ESCAPE || key == SDLK_RETURN)
        searching = false;
      scroll = 0;
      return true;
    }
    if (field >= 0) {
      if (key == SDLK_ESCAPE) {
        field = -1;
        entry.clear();
        return true;
      }
      if (key == SDLK_TAB) {
        int next = (field + ((e.key.mod & SDL_KMOD_SHIFT) ? 15 : 1)) % 16;
        applyField();
        changePage(next / 8);
        field = next;
        return true;
      }
      if (key == SDLK_RETURN || key == SDLK_KP_ENTER)
        applyField();
      if (key == SDLK_BACKSPACE && !entry.empty())
        entry.pop_back();
      return true;
    }
  }
  return false;
}
void Editor::event(const SDL_Event &e) {
  if (play.visible()) return play.event(*this,e);
  if (modManager.visible()) {
    modManager.event(*this, e);
    title();
    return;
  }
  if (atlas.visible()) {atlas.event(*this,e);title();return;}
  if (routeEditor.visible()) {routeEditor.event(*this,e);title();return;}
  if (workspace.visible) return workspace.event(*this,e);
  if (missionPanel.open) return missionPanelEvent(e);
  if(navigation.visible()){
    if(e.type==SDL_EVENT_KEY_DOWN && e.key.key==SDLK_S && e.key.mod&SDL_KMOD_CTRL){if(navigation.commitPending(doc))save();}
    else navigation.event(e,view,doc);
    title();return;
  }
  if (cinema.visible()) {
    if (e.type == SDL_EVENT_KEY_DOWN && e.key.key == SDLK_S &&
        e.key.mod & SDL_KMOD_CTRL)
      save();
    else
      cinema.event(e, view);
    title();
    return;
  }
  if (versions.visible())
    return versions.event(e);
  if (debugger.visible())
    return debugger.event(e);
  if (markerDialog)
    return markerInput(e);
  if (creating)
    return newEvent(e);
  if (areaPanel) {
    if (areas.event(e)) {
      if (areas.dirty()) {
        int choice = unsaved("Apply changes to the area before closing?");
        if (!choice || (choice == 2 && !areas.commitPending()))
          return;
      }
      areaPanel = false;
      areas = Areas{};
    }
    title();
    return;
  }
  if (toolbarConfig.visible())
    return toolbarConfig.event(e);
  if (bindings.visible())
    return bindings.event(e);
  if (audio || texture) {
    if (e.type == SDL_EVENT_KEY_DOWN && e.key.key == SDLK_ESCAPE)
      closeMedia();
    else if (audio)
      audio->event(e);
    else
      texture->event(e);
    return;
  }
  if (modeling) {
    switch (model.event(e)) {
    case ModelViewer::Request::Open:
      return requestModel(false);
    case ModelViewer::Request::Save:
      return requestModel(true);
    case ModelViewer::Request::Close:
      return requestCloseModel();
    case ModelViewer::Request::None:
      break;
    }
    return;
  }
  if (findPanel) {
    findEvent(e);
    return;
  }
  if (profile.running()) {
    profile.event(e);
    return;
  }
  if (eventPanel) {
    if (e.type == SDL_EVENT_KEY_DOWN && e.key.key == SDLK_ESCAPE) {
      if (events.dirty()) {
        const int choice = unsaved("Apply changes to this event before closing?");
        if (!choice || (choice == 2 && !events.commitPending()))
          return;
      }
      eventPanel = false;
    } else
      events.event(e);
    title();
    return;
  }
  if (appearance.visible()) {
    int previous = theme;
    if (appearance.event(e, theme, savedPalette) && theme != previous &&
        !appearance.visible() && !prefs.empty())
      writeAtomic(prefs, std::to_string(theme));
    return;
  }
  if (scripting && e.type == SDL_EVENT_KEY_DOWN && e.key.key == SDLK_S &&
      (e.key.mod & SDL_KMOD_CTRL)) {
    save();
    title();
    return;
  }
  if (scripting) {
    if (e.type == SDL_EVENT_KEY_DOWN &&
        (e.key.key == SDLK_ESCAPE ||
         ((e.key.mod & SDL_KMOD_CTRL) && e.key.key == SDLK_E)))
      scripting = false;
    else
      script.event(e);
    title();
    return;
  }
  if (choosing) {
    if (e.type == SDL_EVENT_MOUSE_MOTION) {
      mx = int(e.motion.x);
      my = int(e.motion.y);
    }
    if (e.type == SDL_EVENT_KEY_DOWN && e.key.key == SDLK_ESCAPE)
      choosing = false;
    if (e.type == SDL_EVENT_MOUSE_BUTTON_DOWN) {
      SDL_Point pt{int(e.button.x), int(e.button.y)};
      for (auto &hit : hits)
        if (SDL_PointInRect(&pt, &hit.box)) {
          hit.click();
          return;
        }
    }
    return;
  }
  if (markerPlacing) {
    if (e.type == SDL_EVENT_KEY_DOWN && e.key.key == SDLK_ESCAPE) {
      markerPlacing = false;
      notice.clear();
      return;
    }
    if (e.type == SDL_EVENT_MOUSE_BUTTON_DOWN && e.button.button == SDL_BUTTON_LEFT) {
      int x = int(e.button.x), y = int(e.button.y);
      markerPlacing = false;
      notice.clear();
      if (inViewport(x, y) && !view.inMap(x, y)) {
        auto point = view.point(x, y);
        double east = snapped(point.first), north = snapped(point.second);
        auto row = insertMarker(marker, east, north, view.ground(east, north));
        notice = "Placed marker   SSN " + to_string(doc.objects()[row].id);
        view.markers = view.show[2] = true;
        return;
      }
    }
  }
  if (mapDrag) {
    if (e.type == SDL_EVENT_MOUSE_MOTION || e.type == SDL_EVENT_MOUSE_BUTTON_UP) {
      const bool end = e.type == SDL_EVENT_MOUSE_BUTTON_UP;
      const double dx = (end ? e.button.x : e.motion.x) - downX;
      const double dy = (end ? e.button.y : e.motion.y) - downY;
      mapMoved |= std::abs(dx) >= 3 || std::abs(dy) >= 3;
      if (mapMoved) {
        const auto scale = view.mapMetersPerPixel();
        double x = ox - dx * scale, y = oy + dy * scale;
        view.focus(x, y, view.ground(x,y));
      } else if (end) {
        auto [x,y] = view.point(downX,downY);
        view.focus(x,y,view.ground(x,y));
      }
      if (end) mapDrag = false;
      return;
    }
    if (e.type == SDL_EVENT_WINDOW_FOCUS_LOST || e.type == SDL_EVENT_KEY_DOWN)
      mapDrag = false;
    else
      return;
  }
  if ((!learn.modal() || menu >= 0) && menuEvent(e)) return;
  if(menu<0&&weather.event(e,view,doc,notice)){title();return;}
  if (menu < 0 && sceneTools.event(e, *this))
    return;
  if (menu < 0 && paint.event(e, view, viewportLeft(), bar, viewportRight() + 3, height, notice)) {
    redraw();
    title();
    return;
  }
  if (menu < 0 && learn.event(e, *this))
    return;
  if (e.type == SDL_EVENT_MOUSE_MOTION) {
    if (splitting) {
      double amount = view.horizontal ? e.motion.y - bar : e.motion.x - viewportLeft();
      int extent = view.horizontal ? height - bar - 27 : viewportRight() - viewportLeft();
      view.splitRatio = std::clamp(amount / std::max(1, extent - 3), .1, .9);
      return;
    }
    if (resizing) {
      int edge = panelRight ? width - int(e.motion.x) : int(e.motion.x);
      preferredSide = std::clamp(edge + 2, 252,
                                 std::min(500, std::max(252, width - 540)));
      return;
    }
    string next;
    SDL_Point point{int(e.motion.x), int(e.motion.y)};
    for (auto &hint : hints)
      if (SDL_PointInRect(&point, &hint.box)) {
        next = hint.name;
        break;
      }
    if (next != hover) {
      hover = next;
      redraw();
    }
  }
  if (splitting && e.type == SDL_EVENT_MOUSE_BUTTON_UP) {
    splitting = false;
    return writeLayout();
  }
  if (resizing && e.type == SDL_EVENT_MOUSE_BUTTON_UP) {
    resizing = false;
    writeLayout();
    return;
  }
  if (e.type == SDL_EVENT_WINDOW_FOCUS_LOST) {
    if (resizing || splitting)
      writeLayout();
    boxing = resizing = splitting = false;
    drag = rotate = pan = false;
    return;
  }
  if (inspectorInput(e))
    return;
  if (e.type == SDL_EVENT_KEY_DOWN) {
    auto key = e.key.key;
    if (key == SDLK_ESCAPE) {
      placing = -1;
      boxing = false;
      brushMode = 0;
      notice.clear();
      group.clear();
      menu = field = -1;
      drag = rotate = pan = false;
      return;
    }
    if (brushMode && (key == SDLK_LEFTBRACKET || key == SDLK_RIGHTBRACKET)) {
      radius = std::clamp(radius + (key == SDLK_LEFTBRACKET ? -1. : 1.), 1., 32.);
      notice = "Brush radius " + to_string(int(radius)) + " m";
      return;
    }
    if (auto cmd = bindings.command(e.key, view, camera); !cmd.empty())
      return action(cmd);
  }
  if (e.type == SDL_EVENT_MOUSE_WHEEL) {
    int x = int(e.wheel.mouse_x), y = int(e.wheel.mouse_y);
    if (list && inPanel(x, y))
      scroll = std::clamp(scroll - int(e.wheel.y * 4), 0, treeMaxScroll);
    else if (view.inMap(x, y))
      view.zoomMap(e.wheel.y);
    else if (inViewport(x, y)) {
      auto &cam = view.cameraAt(x, y);
      cam.distance = std::clamp(cam.distance * std::pow(0.85, e.wheel.y), 3., 500.);
    }
  }
  if (e.type == SDL_EVENT_MOUSE_BUTTON_DOWN) {
    applyField();
    searching = false;
    doubleClick = e.button.clicks == 2;
    mx = downX = int(e.button.x);
    my = downY = int(e.button.y);
    SDL_Point pt{mx, my};
    if (menu < 0 && e.button.button == SDL_BUTTON_RIGHT && my >= 27 && my < bar)
      return action("Customize toolbar");
    if (e.button.button == SDL_BUTTON_LEFT) {
      if (menu < 0 && view.split && inViewport(mx, my) &&
          std::abs((view.horizontal ? my : mx) - view.divider() - 1) <= 4) {
        if (e.button.clicks > 1) {
          view.splitRatio = .5;
          writeLayout();
        } else
          splitting = true;
        return;
      }
      if (menu < 0 && onPanelGrip(mx, my)) {
        if (e.button.clicks > 1) {
          preferredSide = 260;
          writeLayout();
        } else
          resizing = true;
        return;
      }
      for (auto it = hits.rbegin(); it != hits.rend(); ++it)
        if (SDL_PointInRect(&pt, &it->box)) {
          it->click();
          return;
        }
    }
    if (menu >= 0) {
      menu = -1;
      return;
    }
    if (!loaded() || !inViewport(mx, my))
      return;
    if (e.button.button == SDL_BUTTON_RIGHT)
      rotate = true;
    else if (e.button.button == SDL_BUTTON_MIDDLE)
      pan = true;
    else if (e.button.button == SDL_BUTTON_LEFT) {
      if (view.inMap(mx, my)) {
        mapDrag = true;
        mapMoved = false;
        ox = view.x;
        oy = view.y;
        return;
      }
      auto point = view.point(mx, my);
      if (brushMode) {
        view.brush(point.first, point.second, radius, brushMode * .5);
        title();
        return;
      }
      if (placing >= 0 && size_t(placing) < librarySource().objects().size()) {

        double x = point.first, y = point.second;
        if (snap) {
          x = snapped(x);
          y = snapped(y);
        }
        group = {doc.insertFrom(librarySource(), placing, x, y, view.ground(x, y))};
        sel = int(group.front());
        placing = -1;
        list = false;
        title();
        return;
      }
      if (SDL_GetModState() & SDL_KMOD_SHIFT) {
        boxing = true;
        return;
      }
      int hit = view.pick(mx, my);
      if (hit >= 0 && size_t(hit) < doc.objects().size()) {
        if (SDL_GetModState() & SDL_KMOD_CTRL) {
          select(hit, true);
          return;
        }
        if (!mode || std::find(group.begin(), group.end(), size_t(hit)) == group.end())
          select(hit, false);
        else
          sel = hit;
        list = false;
        if (e.button.clicks > 1) {
          auto o = object();
          view.cameraAt(mx, my).focus(o.x, o.y, o.z);
        } else if (mode) {
          auto o = object();
          ox = o.x;
          oy = o.y;
          oz = o.z;
          heading = o.heading;
          auto q = view.point(mx, my);
          startX = q.first;
          startY = q.second;
          drag = true;
        }
      }
    }
  }
  if (e.type == SDL_EVENT_MOUSE_MOTION) {
    mx = int(e.motion.x);
    my = int(e.motion.y);
    auto &cam = view.cameraAt(downX, downY);
    if ((rotate || pan) && &cam != &view.cameraAt(mx, my))
      return;
    if (rotate) {
      cam.yaw += e.motion.xrel * .35 * bindings.look();
      cam.pitch =
          std::clamp(cam.pitch + e.motion.yrel * .3 * bindings.look(), 4., 85.);
    }
    if (pan) {
      auto a = cam.point(downX, downY), b = cam.point(mx, my);
      cam.x += a.first - b.first;
      cam.y += a.second - b.second;
      downX = mx;
      downY = my;
    }
  }
  if (e.type == SDL_EVENT_MOUSE_BUTTON_UP) {
    rotate = pan = false;
    if (boxing) {
      boxing = false;
      pickGroup();
      return;
    }
    if (!drag)
      return;
    drag = false;
    mx = int(e.button.x);
    my = int(e.button.y);
    if (!inViewport(mx, my) || !selected())
      return;
    auto q = view.point(mx, my);
    if (mode == 1) {
      ox += q.first - startX;
      oy += q.second - startY;
      if (snap) {
        ox = snapped(ox);
        oy = snapped(oy);
      }
    }
    if (mode == 2)
      heading += mx - downX;
    if (mode == 3)
      oz += (downY - my) * .1;
    if (group.size() > 1) {
      auto o = object();
      doc.transform(group, ox - o.x, oy - o.y, oz - o.z, heading - o.heading);
    } else
      doc.edit(sel, ox, oy, oz, heading);
    title();
  }
}
