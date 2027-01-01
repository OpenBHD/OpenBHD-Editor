#include "interface.hpp"
#include "atomic.hpp"
#include <iomanip>
#include <sstream>

namespace {
bool campaign(const string &code) {
  return code.size() == 4 && (code.substr(0, 2) == "BH" || code.substr(0, 2) == "TS") &&
         code.find_first_not_of("0123456789", 2) == string::npos;
}
struct Bookmark {
  string code;
  int slot;
  double x, y, z, yaw, pitch, distance;
  bool top;
  bool valid() const {
    return campaign(code) && slot >= 1 && slot <= 3 && std::abs(x) < 1e7 &&
           std::abs(y) < 1e7 && std::abs(z) < 1e7 && std::abs(yaw) < 1e7 &&
           pitch >= 0 && pitch <= 90 && distance >= 3 && distance <= 500;
  }
};
std::vector<Bookmark> read(const fs::path &path) {
  std::error_code ec;
  if (!fs::exists(fs::symlink_status(path, ec)))
    return {};
  if (!fs::is_regular_file(fs::symlink_status(path, ec)) ||
      fs::file_size(path, ec) > 4096)
    throw std::runtime_error("Invalid camera file");
  std::ifstream f(path);
  f.imbue(std::locale::classic());
  std::vector<Bookmark> records;
  while ((f >> std::ws).peek() != EOF) {
    Bookmark b;
    if (records.size() >= 10 ||
        !(f >> b.code >> b.slot >> b.x >> b.y >> b.z >> b.yaw >> b.pitch >>
          b.distance >> b.top) ||
        !b.valid())
      throw std::runtime_error("Invalid camera position");
    records.push_back(b);
  }
  if (!f.eof())
    throw std::runtime_error("Cannot read camera positions");
  return records;
}
} // namespace
void Editor::loadBookmarks() {
  if (liveMcp || prefs.empty() || !campaign(base))
    return;
  try {
    for (auto &b : read(prefs.parent_path() / "cameras.txt")) {
      if (b.code != base)
        continue;
      View v;
      v.focus(b.x, b.y, b.z);
      v.top = b.top;
      v.pitch = b.pitch;
      v.yaw = b.yaw;
      v.distance = b.distance;
      camera.action("Save position " + to_string(b.slot), v);
    }
  } catch (const std::exception &ex) {
    notice = ex.what();
  }
}
void Editor::saveBookmark(int slot) {
  if (liveMcp || prefs.empty() || !campaign(base))
    return;
  try {
    auto file = prefs.parent_path() / "cameras.txt";
    auto list = read(file);
    Bookmark b{base,     slot,       view.x,        view.y,  view.z,
               view.yaw, view.pitch, view.distance, view.top};
    if (!b.valid())
      throw std::runtime_error("Camera outside range");
    list.erase(
        std::remove_if(list.begin(), list.end(),
                       [&](auto &old) { return old.code == base && old.slot == slot; }),
        list.end());
    if (list.size() == 10)
      list.erase(list.begin());
    list.push_back(b);
    std::ostringstream data;
    data.imbue(std::locale::classic());
    data << std::setprecision(17);
    for (auto &entry : list)
      data << entry.code << ' ' << entry.slot << ' ' << entry.x << ' ' << entry.y << ' '
           << entry.z << ' ' << entry.yaw << ' ' << entry.pitch << ' ' << entry.distance
           << ' ' << entry.top << '\n';
    writeAtomic(file, data.str());
    notice = "Saved camera " + to_string(slot) + " for " + base;
  } catch (const std::exception &ex) {
    notice = string("Camera saved for this session only. ") + ex.what();
  }
}
