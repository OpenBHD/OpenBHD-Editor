#include "platform.hpp"
#include <cstdio>
#include <memory>
#include <stdexcept>

namespace {
enum class Action { None, Open, Campaign, SaveAs, Quit, Drop, Audio, Texture };
SDL_Window *window = nullptr;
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
  if (a == Action::Texture || a == Action::Audio)
    SDL_ShowOpenFileDialog(selected, nullptr, window,
                           a == Action::Audio ? &wave : &image, 1, nullptr,
                           false);
  else if (a == Action::Campaign)
    SDL_ShowOpenFolderDialog(selected, nullptr, window, nullptr, false);
  else if (a == Action::SaveAs)
    SDL_ShowSaveFileDialog(selected, nullptr, window, filters, 2, nullptr);
  else
    SDL_ShowOpenFileDialog(selected, nullptr, window, filters, 2, nullptr,
                           false);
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
void dispatch(SDL_Event &e) {
  if (e.type == resultEvent) {
    std::unique_ptr<char, decltype(&SDL_free)> path(
        static_cast<char *>(e.user.data1), SDL_free);
    auto operation = pending, after = resume;
    pending = resume = Action::None;
    if (e.user.code)
      showError("File dialog unavailable. Check your desktop portal.");
    if (!path)
      return;
    if (operation == Action::Audio || operation == Action::Texture)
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
    else if (e.type == SDL_EVENT_DROP_FILE && e.drop.data) {
      drop = e.drop.data;
      guard(Action::Drop);
    } else
      editor->event(e);
  }
}
void draw(Canvas &c) {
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
  editor->draw(c);
  check(SDL_LockSurface(surface));
  bool ok = SDL_ConvertPixels(c.w, c.h, SDL_PIXELFORMAT_XRGB8888,
                              c.pixels.data(), 4 * c.w, surface->format,
                              surface->pixels, surface->pitch);
  SDL_UnlockSurface(surface);
  check(ok);
  check(SDL_UpdateWindowSurface(window));
}
} // namespace
int unsaved(const char *message) {
  const SDL_MessageBoxButtonData buttons[] = {
      {SDL_MESSAGEBOX_BUTTON_ESCAPEKEY_DEFAULT, 0, "Cancel"},
      {0, 1, "Discard"},
      {SDL_MESSAGEBOX_BUTTON_RETURNKEY_DEFAULT, 2, "Save"}};
  SDL_MessageBoxData info{SDL_MESSAGEBOX_WARNING,
                          window,
                          "OpenBHD Editor",
                          message,
                          3,
                          buttons,
                          nullptr};
  int choice = 0;
  if (!SDL_ShowMessageBox(&info, &choice) || choice < 1)
    return 0;
  return choice;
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
  SDL_ShowSimpleMessageBox(SDL_MESSAGEBOX_ERROR, "OpenBHD Editor", s.c_str(),
                           window);
}
void redraw() { painting = true; }
int run(App &app, const std::string &title) {
  int exitCode = 0;
  try {
    SDL_SetAppMetadata("OpenBHD Editor", "0.1", "org.openbhd.Editor");
    check(SDL_Init(SDL_INIT_VIDEO));
    window = SDL_CreateWindow(title.c_str(), 1440, 900, SDL_WINDOW_RESIZABLE);
    check(window != nullptr);
    SDL_SetWindowMinimumSize(window, 960, 640);
    resultEvent = SDL_RegisterEvents(1);
    check(resultEvent != 0);
    editor = &app;
    Canvas frame;
    SDL_StartTextInput(window);
    running = painting = true;
    while (running) {
      if (painting) {
        painting = false;
        draw(frame);
        if (!running)
          break;
      }
      SDL_Event e{};
      check(SDL_WaitEvent(&e));
      int budget = 128;
      do {
        try {
          dispatch(e);
        } catch (const std::exception &ex) {
          showError(ex.what());
        }
        if (e.type != SDL_EVENT_WINDOW_OCCLUDED &&
            (e.type != SDL_EVENT_MOUSE_MOTION || e.motion.state))
          painting = true;
      } while (running && --budget && SDL_PollEvent(&e));
    }
    SDL_StopTextInput(window);
  } catch (const std::exception &ex) {
    showError(ex.what());
    exitCode = 1;
  }
  app.shutdown();
  if (window)
    SDL_DestroyWindow(window);
  window = nullptr;
  editor = nullptr;
  SDL_Quit();
  return exitCode;
}
