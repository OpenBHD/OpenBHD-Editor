// Run under ThreadSanitizer as well as the ordinary test suite.
#include "../src/history.hpp"
#include "../src/live.hpp"
#include <atomic>
#include <cassert>
#include <fstream>
#include <iostream>
#include <random>
#include <stdexcept>
#include <thread>
#ifndef _WIN32
#include <fcntl.h>
#include <unistd.h>
#endif

namespace {
using editor::History;
namespace fs = std::filesystem;
using std::string;

template <class F> int race(F f) {
  std::atomic<int> ready{0}, success{0};
  auto run = [&](int number) {
    ++ready;
    while (ready.load() != 2)
      std::this_thread::yield();
    try {
      f(number);
      ++success;
    } catch (const std::exception &e) {
      std::cerr << "Concurrent operation declined: " << e.what() << "\n";
    }
  };
  std::thread a(run, 0), b(run, 1);
  a.join();
  b.join();
  return success.load();
}
template <class F> void denied(F f) {
  try {
    f();
  } catch (const std::exception &) {
    return;
  }
  throw std::runtime_error("Expected a rejected history operation");
}
void history() {
  auto root = fs::temp_directory_path() /
              ("openbhd-race-" + std::to_string(std::random_device{}()));
  if (!fs::create_directory(root))
    throw std::runtime_error("Cannot create race test folder");
  struct Cleanup {
    fs::path p;
    ~Cleanup() {
      std::error_code ec;
      fs::remove_all(p, ec);
    }
  } cleanup{root};
  auto prefs = root / "profile.txt", file = root / "Mission.bms",
       script = root / "Mission.wac";
  std::ofstream(file) << "Start";
  std::ofstream(script) << "Script 1";
  History editors[2];
  auto opened = race([&](int i) { editors[i].open(prefs, file); });
  assert(opened == 2);
  string last;
  auto contest = [&]() {
    auto n = race([&](int i) { editors[i].commit(i ? "Right" : "Left", last); });
    assert(n == 1);
    auto left = editors[0].list(), right = editors[1].list();
    assert(!left.empty() && left.size() == right.size() &&
           left.front().id == right.front().id);
    last = left.front().id;
    return last;
  };
  auto first = contest();
  std::ofstream(script) << "Script 2";
  auto second = contest();
  assert(editors[0].list().size() == 2);
  editors[1].open(prefs, file);
  std::ofstream(script) << "Unsaved by second editor";
  denied([&] { editors[1].commit("Stale panel", first); });
  denied([&] { editors[1].commit("Stale empty panel", string{}); });
  std::ofstream(script) << "Script 2";
  auto diff = editors[1].compare(first, second);
  assert(diff.size() == 1 && diff.front() == "Changed Mission.wac");
  fs::path restored[2];
  int restoredCount = race([&](int i) { restored[i] = editors[i].restore(first); });
  assert(restoredCount == 1);
  auto target = restored[0].empty() ? restored[1] : restored[0];
  string data;
  std::getline(std::ifstream(target.parent_path() / "Mission.wac"), data);
  assert(data == "Script 1");
  denied([&] { editors[1].restore(first); });
  denied([&] { editors[0].restore(string(40, 'a')); });
  assert(fs::exists(target));
  auto cine = root / "Mission.cine";
  std::ofstream(cine) << "BHDCINE1\ncue\t1\t3\t../../unrelated.wav\ttext\n";
  denied([&] { editors[0].commit("Invalid voice reference"); });
  fs::remove(cine);
#ifndef _WIN32
  fs::remove(script);
  fs::create_symlink(file, script);
  denied([&] { editors[1].commit("Changed path"); });
  fs::remove(script);
#endif
  assert(editors[0].list().size() == 2);
}
#ifndef _WIN32
// Connect only this test process to a pair of anonymous pipes.
struct Pipes {
  int in[2]{}, out[2]{}, savedIn = dup(0), savedOut = dup(1);
  Pipes() {
    if (pipe(in) || pipe(out) || dup2(in[0], 0) < 0 || dup2(out[1], 1) < 0)
      throw std::runtime_error("Cannot redirect test pipes");
    if (fcntl(out[0], F_SETFL, O_NONBLOCK) < 0)
      throw std::runtime_error("Cannot make response checks nonblocking");
    close(in[0]);
    close(out[1]);
  }
  void send(string data) {
    if (write(in[1], data.data(), data.size()) != ssize_t(data.size()))
      throw std::runtime_error("Test request failed");
  }
  void finish() {
    if (in[1] >= 0)
      close(in[1]);
    in[1] = -1;
  }
  ~Pipes() {
    dup2(savedIn, 0);
    dup2(savedOut, 1);
    close(savedIn);
    close(savedOut);
    finish();
    close(out[0]);
  }
};
void live() {
  if (!SDL_Init(SDL_INIT_EVENTS))
    throw std::runtime_error(SDL_GetError());
  Canvas frame{1, 1, {123}};
  for (int mode = 0; mode < 5; ++mode) {
    Pipes io;
    int seen = 0;
    bool disconnected = false;
    auto main = std::this_thread::get_id();
    LivePipe pipe(
        [&](const string &line, const Canvas &current, bool busy) -> string {
          assert(main == std::this_thread::get_id() && current.pixels[0] == 123 &&
                 busy);
          assert(line == std::to_string(seen));
          ++seen;
          return mode == 2 ? string(1024 * 1024, 'x') : line;
        },
        [&] { disconnected = true; });
    pipe.start();
    denied([&] { pipe.start(); });
    if (mode == 0) {
      pipe.stop();
      continue;
    }
    string requests;
    int count = mode == 1 ? 128 : 1;
    for (int n = 0; n < count; ++n)
      requests += std::to_string(n) + "\n";
    io.send(mode == 4 ? string("a\0b", 3) : requests);
    io.finish();
    auto deadline = SDL_GetTicks() + 4000;
    while (!disconnected && SDL_GetTicks() < deadline) {
      SDL_Event event{};
      if (!SDL_WaitEventTimeout(&event, 20) || event.type < SDL_EVENT_USER)
        continue;
      if (mode == 3) {
        pipe.stop();
        pipe.handle(event, frame, true);
        break;
      }
      if (pipe.handle(event, frame, true) && mode == 2 && seen > 0) {
        SDL_Delay(10);
        pipe.stop();
        break;
      }
    }
    if (SDL_GetTicks() >= deadline)
      throw std::runtime_error("Timed out waiting for a live event");
    pipe.stop();
    denied([&] { pipe.start(); });
    if (mode == 1) {
      assert(seen == count && disconnected);
      char buffer[1024];
      auto length = read(io.out[0], buffer, sizeof buffer);
      assert(length == ssize_t(requests.size()) && string(buffer, length) == requests);
    }
    if (mode == 2)
      assert(seen == 1);
    if (mode == 3)
      assert(seen == 0);
    if (mode == 4)
      assert(disconnected && seen == 0);
  }
}
#endif
} // namespace
int main() {
#ifndef _WIN32
  live();
#endif
  history();
  SDL_Quit();
  std::cout << "Live pipe shutdown and concurrent history checks passed\n";
}
