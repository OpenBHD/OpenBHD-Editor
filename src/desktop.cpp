#include "desktop.hpp"
#include <array>
#include <memory>
#include <string>
#include <cstring>
#if defined(OPENBHD_SENTRY_DSN) && !defined(OPENBHD_NO_REPORTS)
#include "desktop-report.hpp"
#endif

namespace desktop {
namespace {
SDL_Tray *tray = nullptr;

void SDLCALL show(void *data, SDL_TrayEntry *) {
  auto *window = static_cast<SDL_Window *>(data);
  SDL_ShowWindow(window);
  SDL_RestoreWindow(window);
  SDL_RaiseWindow(window);
}
void SDLCALL minimize(void *data, SDL_TrayEntry *) {
  SDL_MinimizeWindow(static_cast<SDL_Window *>(data));
}
void SDLCALL quit(void *, SDL_TrayEntry *) {
  SDL_Event e{};
  e.type = SDL_EVENT_QUIT;
  SDL_PushEvent(&e);
}
} // namespace
void monitor() {
  SDL_SetHint(SDL_HINT_APP_ID, "org.openbhd.Editor");
#if defined(OPENBHD_SENTRY_DSN) && !defined(OPENBHD_NO_REPORTS)
  crash::start();
#endif
}
static void setup(SDL_Window *window,bool main) {
  if (!window)
    return;
#if SDL_VERSION_ATLEAST(3, 4, 0)
  static constexpr char hex[] =
#include "desktop-icon.inc"
      ;
  std::array<uint8_t, (sizeof(hex) - 1) / 2> bytes{};
  auto digit = [](char c) { return c <= '9' ? c - '0' : c - 'a' + 10; };
  for (size_t i = 0; i < bytes.size(); ++i)
    bytes[i] = uint8_t(16 * digit(hex[2 * i]) + digit(hex[2 * i + 1]));
  std::unique_ptr<SDL_Surface, decltype(&SDL_DestroySurface)> image(
      SDL_LoadPNG_IO(SDL_IOFromConstMem(bytes.data(), bytes.size()), true),
      SDL_DestroySurface);
  if (image)
    SDL_SetWindowIcon(window, image.get());
  if(!main)return;
  const char *setting = SDL_getenv("OPENBHD_TRAY");
  if (!tray && image && (!setting || std::strcmp(setting, "0") != 0) &&
      std::strcmp(SDL_GetCurrentVideoDriver(), "dummy") != 0) {
    tray = SDL_CreateTray(image.get(), "OpenBHD Mission Editor");
    auto menu = tray ? SDL_CreateTrayMenu(tray) : nullptr;
    auto add = [&](const char *text, SDL_TrayCallback fn) {
      auto entry =
          menu ? SDL_InsertTrayEntryAt(menu, -1, text, SDL_TRAYENTRY_BUTTON) : nullptr;
      if (entry)
        SDL_SetTrayEntryCallback(entry, fn, window);
      return entry != nullptr;
    };
    if (!add("Show editor", show) || !add("Minimize", minimize) || !add("Exit", quit))
      detach();
  }
#endif
  if(!main)return;
#if defined(OPENBHD_SENTRY_DSN) && !defined(OPENBHD_NO_REPORTS)
  if (crash::pending()) {
    auto text = crash::preview() + "\n\nSend this summary and a random event ID to " +
                crash::host + "? Sentry receives your IP address.";
    SDL_MessageBoxButtonData buttons[] = {
        {SDL_MESSAGEBOX_BUTTON_ESCAPEKEY_DEFAULT, 0, "Later"},
        {0, 1, "Discard"},
        {0, 2, "Send report"}};
    SDL_MessageBoxData prompt{SDL_MESSAGEBOX_WARNING,
                              window,
                              "Review editor crash",
                              text.c_str(),
                              3,
                              buttons,
                              nullptr};
    int choice = 0;
    if (SDL_ShowMessageBox(&prompt, &choice)) {
      if (choice == 1)
        crash::discard();
      if (choice == 2 && !crash::send())
        SDL_ShowSimpleMessageBox(SDL_MESSAGEBOX_ERROR, "OpenBHD Editor",
                                 "Report not sent. Kept locally.", window);
    }
  }
#endif
}
void detach() {
  if (tray)
    SDL_DestroyTray(tray);
  tray = nullptr;
}
} // namespace desktop

void desktop::icon(SDL_Window *window){setup(window,false);}
void desktop::attach(SDL_Window *window){setup(window,true);}
