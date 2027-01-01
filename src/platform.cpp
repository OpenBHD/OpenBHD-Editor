#include "desktop.hpp"
#include "window_memory.hpp"
#ifdef OPENBHD_GL
#include "glscene.hpp"
#endif
#ifdef OPENBHD_GPU
#include "gpu.hpp"
#endif
#include "platform.hpp"
#include <cstdio>
#include <filesystem>
#include <memory>
#include <stdexcept>

namespace {
enum class Action {
  None,
  Open,
  Campaign,
  Project,
  SaveAs,
  Quit,
  Drop,
  DropModel,
  Audio,
  Texture,
  NewTexture,
  ImportObj,
  ExportObj,
  CloseModel
};
SDL_Window *window = nullptr;
struct Secondary {
  SDL_Window *window = nullptr;
  std::unique_ptr<AuxiliaryPane> pane;
  Canvas frame;
  bool paint = false;
};
std::array<Secondary, 3> children;
windows::Memory placement;
bool restorePending = false;
Action pending = Action::None, resume = Action::None;
std::string drop;
bool running = false, painting = true;
Uint32 resultEvent;
void check(bool ok) {
  if (!ok)
    throw std::runtime_error(SDL_GetError());
}
void SDLCALL selected(void *, const char *const *paths, int filter) {
  SDL_Event e{};
  e.type = resultEvent;
  e.user.code = paths ? (filter == 1 ? 2 : 0) : 1;
  if (paths && paths[0])
    e.user.data1 = SDL_strdup(paths[0]);
  if (!SDL_PushEvent(&e))
    SDL_free(e.user.data1);
}
void dialog(Action a) {
  static const SDL_DialogFileFilter filters[] = {{"Mission", "bms"},
                                                 {"All files", "*"}};
  pending = a;
  static const SDL_DialogFileFilter wave = {"Wave audio", "wav"},
                                    image = {"Textures", "bmp;tga"};
  static const SDL_DialogFileFilter obj = {"Wavefront OBJ", "obj"};
#ifdef OPENBHD_ASSIMP
  static const SDL_DialogFileFilter models = {"3D models",
                                              "obj;fbx;stl;ply;3ds;dae;gltf;glb"};
#else
  static const auto &models = obj;
#endif
  static const SDL_DialogFileFilter tga = {"Targa texture", "tga"};
  if (a == Action::NewTexture)
    SDL_ShowSaveFileDialog(selected, nullptr, window, &tga, 1, nullptr);
  else if (a == Action::ImportObj)
    SDL_ShowOpenFileDialog(selected, nullptr, window, &models, 1, nullptr, false);
  else if (a == Action::ExportObj) {
#ifdef OPENBHD_MCP
    static const SDL_DialogFileFilter exports[] = {obj, {"Static OpenBHD GLB", "glb"}};
    SDL_ShowSaveFileDialog(selected, nullptr, window, exports, 2, nullptr);
#else
    SDL_ShowSaveFileDialog(selected, nullptr, window, &obj, 1, nullptr);
#endif
  } else if (a == Action::Texture || a == Action::Audio)
    SDL_ShowOpenFileDialog(selected, nullptr, window,
                           a == Action::Audio ? &wave : &image, 1, nullptr, false);
  else if (a == Action::Campaign)
    SDL_ShowOpenFolderDialog(selected, nullptr, window, nullptr, false);
  else if (a == Action::SaveAs || a == Action::Project)
    SDL_ShowSaveFileDialog(selected, nullptr, window, filters, 2, nullptr);
  else
    SDL_ShowOpenFileDialog(selected, nullptr, window, filters, 2, nullptr, false);
}
App *editor = nullptr;
void proceed(Action action) {
  switch (action) {
  case Action::Quit:
    running = false;
    break;
  case Action::Drop:
    editor->opened(drop);
    break;
  case Action::Campaign:
  case Action::Open:
    dialog(action);
    break;
  default:
    break;
  }
}
void guard(Action action) {
  if (pending != Action::None)
    return;
  if (editor->modelDirty()) {
    int choice = unsaved("Export your model edits before closing?");
    if (!choice)
      return;
    if (choice == 2) {
      resume = action;
      dialog(Action::ExportObj);
      return;
    }
  }
  if (action == Action::DropModel)
    return editor->modelFile(drop, false);
  if (action == Action::ImportObj)
    return dialog(action);
  editor->closeModel();
  if (action == Action::CloseModel)
    return;
  if (!editor->closeMedia())
    return;
  if (editor->dirty()) {
    int choice = unsaved("Save changes to the current mission?");
    if (!choice)
      return;
    if (choice == 2 && !editor->save()) {
      if (pending == Action::SaveAs)
        resume = action;
      return;
    }
  }
  proceed(action);
}
// SDL may still deliver queued events after a secondary window closes.
// Route by ID, including stale IDs, so these never reach the main editor.
SDL_WindowID destination(const SDL_Event &e) {
  if (e.type >= SDL_EVENT_WINDOW_FIRST && e.type <= SDL_EVENT_WINDOW_LAST)
    return e.window.windowID;
  if (e.type >= SDL_EVENT_DROP_FILE && e.type <= SDL_EVENT_DROP_POSITION)
    return e.drop.windowID;
  switch (e.type) {
  case SDL_EVENT_MOUSE_BUTTON_DOWN:
  case SDL_EVENT_MOUSE_BUTTON_UP:
    return e.button.windowID;
  case SDL_EVENT_MOUSE_MOTION:
    return e.motion.windowID;
  case SDL_EVENT_MOUSE_WHEEL:
    return e.wheel.windowID;
  case SDL_EVENT_KEY_DOWN:
  case SDL_EVENT_KEY_UP:
    return e.key.windowID;
  case SDL_EVENT_TEXT_INPUT:
    return e.text.windowID;
  case SDL_EVENT_TEXT_EDITING:
    return e.edit.windowID;
  default:
    return 0;
  }
}
void dispatch(SDL_Event &e) {
  auto id = destination(e);
  bool repaint = e.type != SDL_EVENT_WINDOW_OCCLUDED &&
                 (e.type != SDL_EVENT_MOUSE_MOTION || e.motion.state);
  if (id && id != SDL_GetWindowID(window)) {
    for (size_t i = 0; i < children.size(); ++i) {
      auto &child = children[i];
      if (!child.window || id != SDL_GetWindowID(child.window))
        continue;
      if (e.type == SDL_EVENT_WINDOW_CLOSE_REQUESTED ||
          (e.type == SDL_EVENT_KEY_DOWN &&
           ((e.key.key == SDLK_ESCAPE && !child.pane->editing()) ||
            (e.key.key == SDLK_W && (e.key.mod & SDL_KMOD_CTRL))))) {
        closeAuxiliary(PaneKind(i));
        return;
      }
      if (e.type == SDL_EVENT_WINDOW_MOVED || e.type == SDL_EVENT_WINDOW_RESIZED ||
          e.type == SDL_EVENT_WINDOW_MAXIMIZED || e.type == SDL_EVENT_WINDOW_RESTORED)
        placement.slots[i + 1].observe(child.window);
      if (pending == Action::None)
        child.pane->event(e);
      child.paint |= repaint;
      break;
    }
    return;
  }
  if (e.type == SDL_EVENT_WINDOW_MOVED || e.type == SDL_EVENT_WINDOW_RESIZED ||
      e.type == SDL_EVENT_WINDOW_MAXIMIZED || e.type == SDL_EVENT_WINDOW_RESTORED)
    placement.slots[0].observe(window);
  painting |= repaint && !(editor && editor->testing() && e.type == SDL_EVENT_MOUSE_MOTION);
  if (e.type == resultEvent) {
    std::unique_ptr<char, decltype(&SDL_free)> path(static_cast<char *>(e.user.data1),
                                                    SDL_free);
    auto operation = pending, after = resume;
    pending = resume = Action::None;
    if (e.user.code == 1)
      showError("File dialog unavailable. Check your desktop portal.");
    if (!path)
      return;
    if (operation == Action::NewTexture)
      editor->newTexture(path.get());
    else if (operation == Action::ExportObj || operation == Action::ImportObj) {
      std::string name(path.get());
      if (operation == Action::ExportObj && e.user.code == 2 &&
          !std::filesystem::u8path(name).has_extension())
        name += ".glb";
      editor->modelFile(name, operation == Action::ExportObj);
      if (after != Action::None)
        guard(after);
    } else if (operation == Action::Audio || operation == Action::Texture)
      editor->mediaOpened(path.get(), operation == Action::Audio);
    else if (operation == Action::Campaign)
      editor->campaignFolder(path.get());
    else if (operation == Action::Project)
      editor->finishNew(path.get());
    else if (operation == Action::Open)
      editor->opened(path.get());
    else if (operation == Action::SaveAs && editor->savedAs(path.get()))
      proceed(after);
  } else if (pending == Action::None) {
    if (e.type == SDL_EVENT_QUIT || e.type == SDL_EVENT_WINDOW_CLOSE_REQUESTED)
      requestQuit();
    else if (e.type == SDL_EVENT_DROP_FILE && e.drop.data && !editor->testing()) {
      drop = e.drop.data;
      auto path = std::filesystem::u8path(drop);
      auto ext = path.extension().u8string();
      for (auto &ch : ext)
        if (ch >= 'A' && ch <= 'Z')
          ch += 32;
      if (ext == ".tga" && !std::filesystem::is_directory(path))
        editor->modelFile(drop, false);
      else if ((ext == ".bms" && !std::filesystem::is_directory(path)) ||
               (std::filesystem::is_directory(path) &&
                std::filesystem::is_regular_file(path / "localres.pff") &&
                std::filesystem::is_regular_file(path / "resource.pff")))
        guard(Action::Drop);
      else
        guard(Action::DropModel);
    } else
      editor->event(e);
  }
}
template <class Client> void draw(SDL_Window *window, Canvas &c, Client &client) {
  if (SDL_GetWindowFlags(window) & SDL_WINDOW_MINIMIZED)
    return;
  SDL_Surface *surface = SDL_GetWindowSurface(window);
  check(surface != nullptr);
  if (surface->w <= 0 || surface->h <= 0)
    return;
  c.w = surface->w;
  c.h = surface->h;
  if (size_t(c.w) * c.h > 67108864)
    throw std::runtime_error("Editor window too large");
  c.pixels.resize(size_t(c.w) * c.h);
  client.draw(c);
  // A window can resize while its scene is rendering. Never present to a stale
  // surface.
  surface = SDL_GetWindowSurface(window);
  check(surface != nullptr);
  if (surface->w != c.w || surface->h != c.h) {
    redraw();
    return;
  }
  check(SDL_LockSurface(surface));
  bool ok =
      SDL_ConvertPixels(c.w, c.h, SDL_PIXELFORMAT_XRGB8888, c.pixels.data(), 4 * c.w,
                        surface->format, surface->pixels, surface->pitch);
  SDL_UnlockSurface(surface);
  check(ok);
  check(SDL_UpdateWindowSurface(window));
}
} // namespace
bool playMouse(bool enabled) {
  return window && SDL_SetWindowRelativeMouseMode(window, enabled);
}
bool playFullscreen(bool enabled) {
  return window && SDL_SetWindowFullscreen(window, enabled);
}
bool auxiliaryOpen() {
  return std::any_of(children.begin(), children.end(),
                     [](auto &child) { return child.window; });
}
bool auxiliaryOpen(PaneKind kind) {
  return children.at(size_t(kind)).window != nullptr;
}
void openAuxiliary(const std::string &title, std::unique_ptr<AuxiliaryPane> next) {
  if (!window || !next)
    throw std::runtime_error("Editor window unavailable");
  const size_t index = size_t(next->kind());
  auto &child = children.at(index);
  auto &settings = placement.slots[index + 1];
  const bool tools = next->inspector();
  if (!child.window) {
    auto w = SDL_CreateWindow(title.c_str(), tools ? 306 : 960, tools ? 680 : 640,
                              SDL_WINDOW_RESIZABLE | SDL_WINDOW_HIDDEN);
    check(w != nullptr);
    child.window = w;
    SDL_SetWindowMinimumSize(w, tools ? 252 : 480, tools ? 570 : 320);
    if (tools) {
      SDL_SetWindowMaximumSize(w, 500, 4096);
      SDL_StartTextInput(w);
    }
    desktop::icon(w);
    settings.restore(w, tools ? 252 : 480, tools ? 570 : 320, tools ? 500 : 16384);
    child.pane = std::move(next);
  } else {
    if (SDL_GetWindowFlags(child.window) & SDL_WINDOW_MINIMIZED)
      SDL_RestoreWindow(child.window);
    SDL_RaiseWindow(child.window);
  }
  settings.open = true;
  child.paint = painting = true;
}
void closeAuxiliary(PaneKind kind) {
  auto i = size_t(kind);
  auto &child = children.at(i);
  auto &settings = placement.slots[i + 1];
  settings.open = false;
  if (!child.window)
    return;
  settings.observe(child.window);
  if (SDL_TextInputActive(child.window))
    SDL_StopTextInput(child.window);
  SDL_DestroyWindow(child.window);
  child = {};
  painting = true;
}
void closeAuxiliary() {
  for (size_t i = 0; i < children.size(); ++i)
    closeAuxiliary(PaneKind(i));
  restorePending = false;
}
void suspendAuxiliary() {
  for (size_t i = 0; i < children.size(); ++i) {
    if (!children[i].window)
      continue;
    closeAuxiliary(PaneKind(i));
    placement.slots[i + 1].open = true;
  }
  restorePending = true;
}
int unsaved(const char *message) {
  const SDL_MessageBoxButtonData buttons[] = {
      {SDL_MESSAGEBOX_BUTTON_ESCAPEKEY_DEFAULT, 0, "Cancel"},
      {0, 1, "Discard"},
      {SDL_MESSAGEBOX_BUTTON_RETURNKEY_DEFAULT, 2, "Save"}};
  SDL_MessageBoxData info{
      SDL_MESSAGEBOX_WARNING, window, "OpenBHD Editor", message, 3, buttons, nullptr};
  int choice = 0;
  if (!SDL_ShowMessageBox(&info, &choice) || choice < 1)
    return 0;
  return choice;
}
void requestCloseModel() { guard(Action::CloseModel); }
void requestModel(bool exporting) {
  if (pending != Action::None)
    return;
  if (exporting)
    dialog(Action::ExportObj);
  else
    guard(Action::ImportObj);
}
void requestNewTexture() {
  if (pending == Action::None)
    dialog(Action::NewTexture);
}
void requestMedia(bool audio) {
  if (pending == Action::None)
    dialog(audio ? Action::Audio : Action::Texture);
}
void requestProject() {
  if (pending == Action::None)
    dialog(Action::Project);
}
void requestCampaign() { guard(Action::Campaign); }
void requestOpen() { guard(Action::Open); }
void requestQuit() { guard(Action::Quit); }
void requestSaveAs() {
  if (pending == Action::None)
    dialog(Action::SaveAs);
}
void setTitle(const std::string &s) {
  if (window)
    SDL_SetWindowTitle(window, s.c_str());
}
void showError(const std::string &s) {
  std::fprintf(stderr, "%s\n", s.c_str());
  SDL_ShowSimpleMessageBox(SDL_MESSAGEBOX_ERROR, "OpenBHD Editor", s.c_str(), window);
}
void redraw() { painting = true; }
int run(App &app, const std::string &title, EventPump *pump) {
  int exitCode = 0;
  try {
    SDL_SetAppMetadata("OpenBHD Editor", "0.1", "org.openbhd.Editor");
    check(SDL_Init(SDL_INIT_VIDEO));
    placement.load(app.windowSettings());
    restorePending = true;
    window = SDL_CreateWindow(title.c_str(), 1440, 900,
                              SDL_WINDOW_RESIZABLE | SDL_WINDOW_HIDDEN);
    check(window != nullptr);
    SDL_SetWindowMinimumSize(window, 960, 640);
    placement.slots[0].restore(window, 960, 640, 16384);
    desktop::attach(window);
    SDL_SetWindowHitTest(
        window,
        [](SDL_Window *w, const SDL_Point *point, void *) SDLCALL {
          int width = 0, height = 0;
          SDL_GetWindowSize(w, &width, &height);
          if (!(SDL_GetWindowFlags(w) &
                (SDL_WINDOW_MAXIMIZED | SDL_WINDOW_FULLSCREEN)) &&
              width - point->x <= 19 && height - point->y <= 19)
            return SDL_HITTEST_RESIZE_BOTTOMRIGHT;
          return SDL_HITTEST_NORMAL;
        },
        nullptr);
    resultEvent = SDL_RegisterEvents(1);
    check(resultEvent != 0);
    editor = &app;
    Canvas frame;
    SDL_StartTextInput(window);
    running = painting = true;
    if (pump)
      pump->start();
    Uint64 nextFrame = 0, previous = 0;
    while (running) {
      const bool playing = app.animating() && pending == Action::None &&
                           !(SDL_GetWindowFlags(window) & SDL_WINDOW_MINIMIZED);
      if (playing) {
        // Play follows elapsed time. Keep timeline, model and debugger ticks at 50 ms.
        const Uint64 interval = app.testing() ? 16666667 : 50000000;
        const auto now = SDL_GetTicksNS();
        if (!nextFrame) {
          previous = now;
          nextFrame = now + interval;
        }
        if (now >= nextFrame) {
          app.advance(double(now - previous) * 1.e-9);
          previous = now;
          painting = true;
          nextFrame += interval;
          if (nextFrame <= now) nextFrame = now + interval;
        }
      } else
        nextFrame = 0;
      if (painting) {
        painting = false;
        if (restorePending && app.canRestoreWindows() && !app.testing()) {
          restorePending = false;
          for (size_t i = 0; i < children.size(); ++i) {
            if (!placement.slots[i + 1].open || children[i].window)
              continue;
            try {
              app.restoreWindow(PaneKind(i));
            } catch (const std::exception &ex) {
              closeAuxiliary(PaneKind(i));
              SDL_Log("%s", ex.what());
            }
          }
        }
        draw(window, frame, app);
        for (auto &child : children)
          child.paint = child.window != nullptr;
        if (!running)
          break;
      }
      for (size_t i = 0; i < children.size(); ++i) {
        auto &child = children[i];
        if (!child.window || !child.paint)
          continue;
        child.paint = false;
        try {
          draw(child.window, child.frame, *child.pane);
        } catch (const std::exception &ex) {
          closeAuxiliary(PaneKind(i));
          showError(ex.what());
        }
      }
      SDL_Event e{};
      if (playing) {
        const auto now = SDL_GetTicksNS();
        const int wait = now < nextFrame ? int((nextFrame - now + 999999) / 1000000) : 0;
        if (!SDL_WaitEventTimeout(&e, wait))
          continue;
      } else
        check(SDL_WaitEvent(&e));
      int budget = 128;
      do {
        try {
          if (pump && pump->handle(e, frame, pending != Action::None)) {
            painting = true;
            break;
          }
          dispatch(e);
        } catch (const std::exception &ex) {
          showError(ex.what());
        }
      } while (running && --budget && SDL_PollEvent(&e));
    }
    SDL_StopTextInput(window);
  } catch (const std::exception &ex) {
    showError(ex.what());
    exitCode = 1;
  }
  if (pump)
    pump->stop();
  if (window) {
    if (!app.testing())
      placement.slots[0].observe(window);
    suspendAuxiliary();
    if (!exitCode)
      placement.save();
  }
  closeAuxiliary();
  app.finish();
  app.shutdown();
  desktop::detach();
  if (window)
    SDL_DestroyWindow(window);
  window = nullptr;
  editor = nullptr;
#ifdef OPENBHD_GPU
  GpuScene::shutdown();
#endif
#ifdef OPENBHD_GL
  GlScene::shutdown();
#endif
  SDL_Quit();
  return exitCode;
}
