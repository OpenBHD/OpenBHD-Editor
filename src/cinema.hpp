#pragma once
class SaveBatch;
#include "platform.hpp"
#include "view.hpp"
#include <array>
#include <filesystem>
#include <memory>

struct Palette;
class Cinema {
public:
  struct Shot {
    double x = 0, y = 0, z = 0, yaw = 0, pitch = 0, duration = 3, delay = 0;
    int event = -1;
    std::string motion = "smooth", voice, subtitle;
  };
  using Tracks = std::array<std::vector<Shot>, 3>;
  static Shot blend(const Shot &, const Shot &, double fraction);
  static Shot capture(const View &);
  static Tracks decode(const std::string &, int events);
  static std::string encode(const Tracks &, int events);
  void replace(Tracks next,int count){
    auto checked=decode(encode(next,count),count);
    film=std::move(checked);
    modified=true;
  }
  const Tracks &tracks() const { return film; }
  void load(const std::filesystem::path &, int events);
  void save(const std::filesystem::path &, int events, SaveBatch *batch = nullptr);
  void open(View &, int events, const std::filesystem::path &);
  void event(const SDL_Event &, View &);
  void draw(Canvas &, const Palette &, View &, const editor::Document &);
  void dialogue(){page=2;select(0);}
  bool visible() const { return bool(camera); }
  bool playing() const { return running; }
  bool dirty() const { return modified || field >= 0; }

private:
  Tracks film;
  std::unique_ptr<View> camera;
  std::shared_ptr<SDL_AudioStream> audio;
  Shot eye;
  std::filesystem::path source, project;
  std::string status, entry;
  int page = 0, index = 0, scroll = 0, field = -1, events = 0, viewLeft = 0,
      viewBottom = 0;
  bool running = false, modified = false, replacing = false, looking = false;
  uint64_t started = 0;
  double cursor = 0;
  struct Hit {
    SDL_Rect rect;
    int id;
  };
  std::vector<Hit> hits;
  std::vector<Shot> &rows() { return film[page]; }
  void select(int row);
  void finish();
  void action(int);
  void seek(double);
  void listen();
  double total() const;
};
