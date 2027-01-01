#pragma once
class SaveBatch;
#include "platform.hpp"
#include <filesystem>

class Script {
  struct State {
    std::string text;
    size_t caret = 0, anchor = 0;
  };
  State current;
  std::string saved, eol;
  std::filesystem::path path;
  std::vector<State> undo, redo;
  std::vector<size_t> starts{0};
  bool initialized = false;
  bool scrolling = false;
  size_t top = 0, left = 0, rows = 1, cols = 1;
  void replace(const std::string &);
  size_t endOf(size_t line) const;
  void index();

public:
  int theme = 0;
  void open(std::filesystem::path);
  void loadText(std::string text);
  void replaceAll(const std::string &text);
  const std::string &content() const { return current.text; }
  bool loaded() const { return initialized; }
  void draw(Canvas &);
  void event(const SDL_Event &);
  bool dirty() const { return current.text != saved; }
  void save(SaveBatch *batch = nullptr);
};
