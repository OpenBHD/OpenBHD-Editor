#pragma once
#include "mod_convert.hpp"
#include <filesystem>
#include <map>
#include <set>
#include <string>

namespace modding {
struct Dependency {
  std::string name, version;
};
struct Binding {
  int type = 0;
  std::string model, texture;
};
struct Config {
  std::string version = "1.0.0";
  bool enabled = true;
  std::vector<Dependency> dependencies;
  std::vector<Binding> overrides;
};
struct Result {
  std::vector<Dependency> order;
  std::map<int, std::string> owners;
  std::vector<std::string> notes;
  size_t bytes = 0;
  bool enabled = false;
  Bytes models;
};
bool available();
Config parse(const std::string &);
std::string encode(const Config &);
std::string report(const Result &);
Config load(const std::filesystem::path &mission);
void save(const std::filesystem::path &mission, const Config &);
std::vector<Dependency> dependencies(const std::filesystem::path &mission);
std::vector<std::string> assets(const std::filesystem::path &mission);
Result compile(const std::filesystem::path &mission, const Config &,
               const std::set<int> &used = {});
std::filesystem::path package(const std::filesystem::path &mission,
                              const std::string &base, const std::set<int> &used = {});
} // namespace modding
