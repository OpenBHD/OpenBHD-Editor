#pragma once
#include "platform.hpp"
#include <filesystem>

struct Editor;
struct Palette;
namespace editor {
class Document;
}
class Debugger {
  struct Panel;
  std::shared_ptr<Panel> panel;

public:
  void open(const std::filesystem::path &game, const std::string &code,
            const editor::Document &doc, const std::string &script,
            const std::vector<uint8_t> &land);
  template <class App> void open(App &app) {
    app.ensureScript();
    open(app.game, app.base, app.doc, app.script.content(),
         app.view.landBytes());
  }
  bool visible() const { return bool(panel); }
  bool playing() const;
  void draw(Canvas &, const Palette &);
  void event(const SDL_Event &);
  void tick();
  void close() { panel.reset(); }
  int ticks() const;
};
