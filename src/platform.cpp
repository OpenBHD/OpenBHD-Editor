#include "desktop.hpp"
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
  SaveAs,
  Quit,
  Drop,
  DropModel,
  Audio,
  Texture,
  ImportObj,
  ExportObj,
  CloseModel
};
SDL_Window *window = nullptr;
SDL_Window *aux = nullptr;
std::unique_ptr<AuxiliaryPane> pane;
Canvas auxFrame;
bool auxPainting = false;
Action pending = Action::None, resume = Action::None;
std::string drop;
bool running = false, painting = true;
Uint32 resultEvent;
void check(bool ok) {
  if (!ok)
    throw std::runtime_error(SDL_GetError());
}
void SDLCALL selected(void *, const char *const *paths, int) {
  SDL_Event e{};
  e.type = resultEvent;
  e.user.code = paths ? 0 : 1;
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
  static const SDL_DialogFileFilter models = {"3D models", "obj;fbx;stl;ply;3ds;dae;gltf;glb"};
#else
  static const auto &models = obj;
#endif
  if (a == Action::ImportObj)
    SDL_ShowOpenFileDialog(selected, nullptr, window, &models, 1, nullptr, false);
  else if (a == Action::ExportObj)
    SDL_ShowSaveFileDialog(selected, nullptr, window, &obj, 1, nullptr);
  else if (a == Action::Texture || a == Action::Audio)
    SDL_ShowOpenFileDialog(selected, nullptr, window,
                           a == Action::Audio ? &wave : &image, 1, nullptr, false);
  else if (a == Action::Campaign)
    SDL_ShowOpenFolderDialog(selected, nullptr, window, nullptr, false);
  else if (a == Action::SaveAs)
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
    int choice = unsaved("Export your model edits to an OBJ file before closing?");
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
    if (!aux || id != SDL_GetWindowID(aux))
      return;
    if (e.type == SDL_EVENT_WINDOW_CLOSE_REQUESTED ||
        (e.type == SDL_EVENT_KEY_DOWN &&
         ((e.key.key == SDLK_ESCAPE && !pane->editing()) ||
          (e.key.key == SDLK_W && (e.key.mod & SDL_KMOD_CTRL))))) {
      closeAuxiliary();
      return;
    }
    if (pending == Action::None)
      pane->event(e);
    auxPainting |= repaint;
    return;
  }
  painting |= repaint;
  if (e.type == resultEvent) {
    std::unique_ptr<char, decltype(&SDL_free)> path(static_cast<char *>(e.user.data1),
                                                    SDL_free);
    auto operation = pending, after = resume;
    pending = resume = Action::None;
    if (e.user.code)
      showError("File dialog unavailable. Check your desktop portal.");
    if (!path)
      return;
    if (operation == Action::ExportObj || operation == Action::ImportObj) {
      editor->modelFile(path.get(), operation == Action::ExportObj);
      if (after != Action::None)
        guard(after);
    } else if (operation == Action::Audio || operation == Action::Texture)
      editor->mediaOpened(path.get(), operation == Action::Audio);
    else if (operation == Action::Campaign)
      editor->campaignFolder(path.get());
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
      else if (ext == ".bms" && !std::filesystem::is_directory(path))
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
bool auxiliaryOpen() { return aux != nullptr; }
void openAuxiliary(const std::string &title, std::unique_ptr<AuxiliaryPane> next) {
  if (!window || !next)
    throw std::runtime_error("Editor window unavailable");
  const bool tools = next->inspector();
  if (aux && pane->inspector() != tools)
    closeAuxiliary();
  if (!aux) {
    aux = SDL_CreateWindow(title.c_str(), tools ? 306 : 960, tools ? 680 : 640,
                           SDL_WINDOW_RESIZABLE);
    check(aux != nullptr);
    SDL_SetWindowMinimumSize(aux, tools ? 252 : 480, tools ? 570 : 320);
    if (tools) {
      SDL_SetWindowMaximumSize(aux, 500, 4096);
      SDL_StartTextInput(aux);
    }
  } else {
    SDL_SetWindowTitle(aux, title.c_str());
    if (SDL_GetWindowFlags(aux) & SDL_WINDOW_MINIMIZED)
      SDL_RestoreWindow(aux);
    SDL_RaiseWindow(aux);
  }
  pane = std::move(next);
  auxPainting = painting = true;
}
void closeAuxiliary() {
  if (aux) {
    if (SDL_TextInputActive(aux))
      SDL_StopTextInput(aux);
    SDL_DestroyWindow(aux);
  }
  aux = nullptr;
  pane.reset();
  auxFrame = {};
  auxPainting = false;
  painting = true;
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
void requestMedia(bool audio) {
  if (pending == Action::None)
    dialog(audio ? Action::Audio : Action::Texture);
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
    window = SDL_CreateWindow(title.c_str(), 1440, 900, SDL_WINDOW_RESIZABLE);
    check(window != nullptr);
    desktop::attach(window);
    SDL_SetWindowMinimumSize(window, 960, 640);
    SDL_SetWindowHitTest(window, [](SDL_Window *w,const SDL_Point *point,void*) SDLCALL {
      int width=0,height=0;
      SDL_GetWindowSize(w,&width,&height);
      if(!(SDL_GetWindowFlags(w)&(SDL_WINDOW_MAXIMIZED|SDL_WINDOW_FULLSCREEN)) &&
         width-point->x<=19 && height-point->y<=19)
        return SDL_HITTEST_RESIZE_BOTTOMRIGHT;
      return SDL_HITTEST_NORMAL;
    },nullptr);
    resultEvent = SDL_RegisterEvents(1);
    check(resultEvent != 0);
    editor = &app;
    Canvas frame;
    SDL_StartTextInput(window);
    running = painting = true;
    if (pump)
      pump->start();
    Uint64 nextFrame = 0;
    while (running) {
      const bool playing = app.animating() && pending == Action::None &&
                           !(SDL_GetWindowFlags(window) & SDL_WINDOW_MINIMIZED);
      if (playing) {
        auto now = SDL_GetTicks();
        if (!nextFrame)
          nextFrame = now + 50;
        if (now >= nextFrame) {
          app.advance();
          painting = true;
          nextFrame = now + 50;
        }
      } else
        nextFrame = 0;
      if (painting) {
        painting = false;
        draw(window, frame, app);
        auxPainting = aux != nullptr;
        if (!running)
          break;
      }
      if (aux && auxPainting) {
        auxPainting = false;
        try {
          draw(aux, auxFrame, *pane);
        } catch (const std::exception &ex) {
          closeAuxiliary();
          showError(ex.what());
        }
      }
      SDL_Event e{};
      if (playing) {
        auto now = SDL_GetTicks();
        if (!SDL_WaitEventTimeout(&e, now < nextFrame ? int(nextFrame - now) : 0))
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
