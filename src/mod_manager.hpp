#pragma once
#include "platform.hpp"

struct Editor;
class ModManager {
  struct State;
  std::shared_ptr<State> state;

public:
  void open(Editor &);
  bool visible() const { return bool(state); }
  bool dirty() const;
  void save();
  void close() { state.reset(); }
  void draw(Editor &);
  void event(Editor &, const SDL_Event &);
};
