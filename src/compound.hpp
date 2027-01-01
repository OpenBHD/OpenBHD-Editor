#pragma once
class SaveBatch;

#include "document.hpp"
#include <map>

namespace editor {
struct Placement {
  double x = 0, y = 0, z = 0, heading = 0;
};
using Path = std::vector<Placement>;

class Compounds {
  std::map<std::string, Document::Group> groups;
  bool modified = false;
  std::filesystem::path source;
  static void checkGroup(const Document::Group &);
  static void position(Document::Group &, Placement, double angle, double scale,
                       bool anchor);

public:
  void store(const std::string &, const Document &, const Selection &);
  void remove(const std::string &);
  std::vector<std::string> names() const;
  Selection stamp(Document &, const std::string &, Placement, double angle = 0,
                  double scale = 1) const;
  static Path sample(const Path &, double spacing, double angle = 0);
  static Selection placeLine(Document &, size_t staticIndex,
                             const Path &samples,
                             const Document *library = nullptr);
  static Selection transform(Document &, const Selection &, Placement offset,
                             double angle, double scale, bool duplicate);
  void load(const std::filesystem::path &mission);
  void save(const std::filesystem::path &mission, SaveBatch *batch = nullptr);
  bool dirty() const { return modified; }
};
} // namespace editor
