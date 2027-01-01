#pragma once
#include "platform.hpp"
#include <filesystem>
#include <memory>
struct Palette;

class AudioPanel {
  using Samples = std::vector<int16_t>;
  struct Clip {
    std::shared_ptr<const Samples> data;
    size_t begin = 0, end = 0;
    int channels = 0, rate = 0;
  };
  Clip clip;
  std::shared_ptr<const Samples> saved;
  std::vector<Clip> past, future;
  std::shared_ptr<SDL_AudioStream> stream;
  std::filesystem::path path, mission;
  bool loop = false;
  int field = 0, targetRate = 0;
  double gain = -3;
  std::string input, name;
  std::string encode() const;
  void exportVoice();
  void finish();
  int channels = 0, rate = 0, width = 0, height = 0;
  size_t anchor = 0;
  bool selecting = false;
  std::string status;
  size_t frames() const { return clip.data ? clip.data->size() / channels : 0; }
  void play();
  void action(int);

public:
  void setMission(const std::filesystem::path &p) { mission = p; }
  void open(std::filesystem::path);
  void draw(Canvas &, const Palette &);
  void event(const SDL_Event &);
  void stop();
  bool dirty() const { return clip.data != saved; }
  void save();
};
