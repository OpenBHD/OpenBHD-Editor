#pragma once
#include <SDL3/SDL.h>
#include <array>
#include <optional>
#include <string>
struct Editor;

struct Workspace {
  int width = 260;
  bool swap = false;
  int grid = 3, snapIndex = 2;
  bool snap = false, right = false, hidden = false;
  int corner = 0;
  bool mini = false, gridFold = false, showFold = false, split = false,
       horizontal = false;
  double ratio = .5;
  int miniSize = 180;
  bool reverse = false, dual = false;
  Workspace() = default;
  explicit Workspace(const Editor &);
  void apply(Editor &) const;
  std::string encode() const;
  static std::optional<Workspace> parse(const std::string &, bool legacy = false);
};

struct WorkspaceDialog {
  using Slots = std::array<std::optional<Workspace>, 3>;
  Slots saved{}, draft{};
  Workspace previous;
  int slot = 0, row = 0, x = 0, y = 0, dx = 0, dy = 0;
  bool visible = false, dragging = false;
  std::string message;
  void open(Editor &);
  void draw(Editor &);
  void event(Editor &, const SDL_Event &);
  void cancel(Editor &);
  void apply(Editor &);
  void step(Editor &, int, int);
};
