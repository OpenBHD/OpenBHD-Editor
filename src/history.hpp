#pragma once
#include <cstdint>
#include <filesystem>
#include <map>
#include <optional>
#include <string>
#include <vector>

namespace editor {
class History {
  using Path = std::filesystem::path;
  using Tree = std::map<std::string, std::string>;
  Path mission, repository;
  std::vector<std::string> tracked;
  std::string run(std::vector<std::string>, const std::string &input = {},
                  size_t maximum = 65536, bool missing = false) const;
  Tree working(bool store) const;
  Tree snapshot(const std::string &id) const;
  Path relative(const std::string &) const;

public:
  struct Revision {
    std::string id, message;
    int64_t timestamp;
  };
  // Explicit opt-in only. The constructor performs no IO or Git discovery.
  void open(const Path &prefs, const Path &mission,
            const std::vector<Path> &assets = {});
  std::vector<Revision> list() const;
  // An empty expected head means the user saw no revisions.
  std::string commit(const std::string &message,
                     const std::optional<std::string> &expectedHead = std::nullopt);
  std::vector<std::string> compare(const std::string &id,
                                   const std::string &otherId = {}) const;
  Path restore(const std::string &id) const;
};
} // namespace editor
