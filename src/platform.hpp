#pragma once
#include <SDL3/SDL.h>
#include <cstdint>
#include <memory>
#include <filesystem>
#include <string>
#include <vector>

struct Canvas {
  int w = 0, h = 0;
  std::vector<uint32_t> pixels;
  void text(int x, int y, const std::string &s, uint32_t rgb, bool bold = false);
  int width(const std::string &s, bool bold = false);
};

// An auxiliary window owns only its view. The main editor owns the document.
enum class PaneKind { Camera, Map, Tools };
struct AuxiliaryPane {
  virtual ~AuxiliaryPane() = default;
  virtual PaneKind kind() const {
    return inspector() ? PaneKind::Tools : PaneKind::Camera;
  }
  virtual bool inspector() const { return false; }
  virtual bool editing() const { return false; }
  virtual void draw(Canvas &) = 0;
  virtual void event(const SDL_Event &) = 0;
};
void openAuxiliary(const std::string &title, std::unique_ptr<AuxiliaryPane> pane);
void closeAuxiliary();
void closeAuxiliary(PaneKind);
void suspendAuxiliary();
bool auxiliaryOpen(PaneKind);
bool auxiliaryOpen();
bool playFullscreen(bool);
bool playMouse(bool);

struct App {
  virtual ~App() = default;
  virtual void draw(Canvas &) = 0;
  virtual void event(const SDL_Event &) = 0;
  virtual bool dirty() const = 0;
  virtual bool save() = 0;
  virtual std::filesystem::path windowSettings() const { return {}; }
  virtual bool canRestoreWindows() const { return false; }
  virtual void restoreWindow(PaneKind) {}
  virtual void newTexture(const std::string &) {}
  virtual void mediaOpened(const std::string &, bool) {}
  virtual bool modelDirty() const { return false; }
  virtual void modelFile(const std::string &, bool) {}
  virtual void closeModel() {}
  virtual bool closeMedia() { return true; }
  virtual void shutdown() {}
  virtual bool testing() const { return false; }
  virtual bool animating() const { return false; }
  virtual void advance(double = .05) {}
  virtual void finish() {}
  virtual void finishNew(const std::string &) {}
  virtual void campaignFolder(const std::string &) {}
  virtual void opened(const std::string &path) = 0;
  virtual bool savedAs(const std::string &path) = 0;
};

struct EventPump {
  virtual ~EventPump() = default;
  virtual void start() = 0;
  virtual bool handle(const SDL_Event &, const Canvas &, bool busy) = 0;
  virtual void stop() = 0;
};
int run(App &app, const std::string &title, EventPump *pump = nullptr);
void requestOpen();
void requestNewTexture();
void requestMedia(bool audio);
void requestModel(bool exporting);
void requestCloseModel();
int unsaved(const char *);
void requestCampaign();
void requestProject();
void requestSaveAs();
void requestQuit();
void setTitle(const std::string &title);
void showError(const std::string &msg);
void redraw();
