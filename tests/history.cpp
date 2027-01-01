#include "../src/history.hpp"
#include <cassert>
#include <fstream>
#include <iostream>
#include <stdexcept>
namespace fs = std::filesystem;
using std::string;

template <class Fn> void rejects(Fn fn) {
  try {
    fn();
  } catch (const std::exception &) {
    return;
  }
  throw std::runtime_error("Unsafe history operation succeeded");
}
string read(const fs::path &file) {
  std::ifstream input(file, std::ios::binary);
  return string(std::istreambuf_iterator<char>(input), {});
}
int main(int argc, char **argv) {
  assert(argc == 2);
  auto dir = fs::path(argv[1]) / "test mission";
  auto prefs = fs::path(argv[1]) / "user" / "appearance.txt";
  fs::create_directories(dir / "assets");
  fs::create_directories(prefs.parent_path());
  auto path = dir / "test & copy.bms";
  auto wac = dir / "test & copy.wac";
  auto asset = dir / "assets" / "barrel.glb";
  std::ofstream(path) << "example";
  fs::create_directory(dir / "voices");
  std::ofstream(dir / "voices" / "briefing.wav") << "test";
  std::ofstream(dir / "voices" / "unused.wav") << "unused";
  std::ofstream(dir / "test & copy.cine", std::ios::binary)
      << "BHDCINE1\ncue\t1\t-1\t3\tbriefing.wav\tBriefing\n";
  std::ofstream(dir / "skip.pff") << "ignore";
  std::ofstream(dir / "unrelated.png") << "ignore";
  string bytes(130000, '\0');
  bytes[1000] = 'a';
  std::ofstream(asset, std::ios::binary).write(bytes.data(), bytes.size());
  editor::History h;
  assert(!fs::exists(prefs.parent_path() / "history"));
  h.open(prefs, path, {asset});
  assert(h.list().empty());
  auto repo = fs::directory_iterator(prefs.parent_path() / "history")->path();
  assert(repo.extension() == ".git" && !fs::exists(repo / ".git"));
#ifndef _WIN32
  // A hook or required clean filter would reject the first commit if enabled.
  fs::create_directories(repo / "hooks");
  auto hook = repo / "hooks" / "reference-transaction";
  std::ofstream(hook) << "#!/bin/sh\nexit 1\n";
  fs::permissions(hook, fs::perms::owner_all);
  fs::create_directories(repo / "info");
  std::ofstream(repo / "info" / "attributes") << "*.bms filter=reject\n";
  std::ofstream(repo / "config", std::ios::app)
      << "[filter \"reject\"]\n clean = false\n required = true\n";
#endif
  rejects([&] { h.commit("bad\nmessage"); });
  auto first = h.commit("First revision");
  assert(!fs::exists(dir / ".git"));
  assert(h.list().at(0).message == "First revision");
  assert(h.compare(first).empty());
  rejects([&] { h.commit("No changes"); });
  std::ofstream(path) << "second";
  std::ofstream(wac) << "wave";
  assert(h.compare(first).size() == 2);
  auto second = h.commit("Edit mission");
  auto log = h.list();
  assert(log.size() == 2 && log[0].id == second && log[1].id == first);
  assert(h.compare(first, second).size() == 2);
  auto restored = h.restore(first);
  assert(read(restored) == "example" && read(path) == "second");
  assert(!fs::exists(restored.parent_path() / "skip.pff"));
  assert(read(restored.parent_path() / "voices" / "briefing.wav") == "test");
  assert(!fs::exists(restored.parent_path() / "voices" / "unused.wav"));
  assert(!fs::exists(restored.parent_path() / "unrelated.png"));
  assert(read(restored.parent_path() / "assets" / "barrel.glb") == bytes);
  rejects([&] { h.restore(first); });
  rejects([&] { h.restore("--help"); });
  rejects([&] { h.restore(string(40, '0')); });
  editor::History reopened;
  reopened.open(prefs, path, {asset});
  assert(reopened.list().size() == 2 && reopened.compare(second).empty());
  auto separate = dir / "other.bms";
  std::ofstream(separate) << "other";
  reopened.open(prefs, separate);
  assert(reopened.list().empty());
  rejects([&] { reopened.restore(first); });
  rejects([&] { h.open(prefs, path, {dir / "skip.pff"}); });
  rejects([&] { h.open(prefs, path, {path}); });
#ifndef _WIN32
  fs::remove(wac);
  fs::create_symlink(dir / "skip.pff", wac);
  rejects([&] { h.commit("symlink"); });
#endif
  std::cout << "Mission history, binary asset restore and path checks passed\n";
}
