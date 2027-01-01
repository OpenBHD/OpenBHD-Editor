#include "mod_project.hpp"
#include "atomic.hpp"
#include <algorithm>
#include <array>
#include <fstream>
#include <sstream>
#ifdef OPENBHD_MCP
#include <nlohmann/json.hpp>
#endif

namespace modding {
using std::string;
namespace fs = std::filesystem;
using Path = fs::path;
#ifndef OPENBHD_MCP
bool available() { return false; }
[[noreturn]] static void unavailable() {
  throw std::runtime_error("Rebuild the editor with JSON_INCLUDE to use mod projects");
}
Config parse(const string &) { unavailable(); }
string encode(const Config &) { unavailable(); }
string report(const Result &) { unavailable(); }
Config load(const Path &) { unavailable(); }
void save(const Path &, const Config &) { unavailable(); }
std::vector<Dependency> dependencies(const Path &) { unavailable(); }
std::vector<string> assets(const Path &) { unavailable(); }
Result compile(const Path &, const Config &, const std::set<int> &) { unavailable(); }
Path package(const Path &, const string &, const std::set<int> &) { unavailable(); }
#else
bool available() { return true; }
namespace {
using Json = nlohmann::json;
constexpr size_t mib = 1024 * 1024;
void check(bool ok, const string &error = "Invalid mod manifest") {
  if (!ok)
    throw std::runtime_error(error);
}
string lower(string s) {
  for (auto &c : s)
    if (c >= 'A' && c <= 'Z')
      c += 32;
  return s;
}
bool portable(const string &s) {
  if (s.empty() || s.size() > 48 ||
      s.find_first_not_of(
          "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789_-") !=
          string::npos)
    return false;
  auto v = lower(s);
  return v != "con" && v != "prn" && v != "aux" && v != "nul" &&
         !(v.size() == 4 && (v.substr(0, 3) == "com" || v.substr(0, 3) == "lpt") &&
           v[3] >= '0' && v[3] <= '9');
}
bool assetName(const string &name, const string &ext) {
  return name.size() > 4 && lower(name.substr(name.size() - 4)) == ext &&
         portable(name.substr(0, name.size() - 4));
}
void version(const string &s) {
  size_t from = 0;
  for (int i = 0; i < 3; ++i) {
    auto end = s.find('.', from);
    auto part = s.substr(from, end - from);
    check((end == string::npos) == (i == 2) && !part.empty() && part.size() <= 4 &&
              (part.size() == 1 || part[0] != '0') &&
              part.find_first_not_of("0123456789") == string::npos,
          "Use an exact three-part version such as 1.2.0");
    from = end + 1;
  }
}
void validate(const Config &c) {
  version(c.version);
  check(c.dependencies.size() <= 16 && c.overrides.size() <= 128,
        "Use up to 16 dependencies and 128 replacements");
  std::set<string> names;
  std::set<int> types;
  for (auto &d : c.dependencies) {
    check(portable(d.name) && names.insert(lower(d.name)).second,
          "Invalid or duplicate project name");
    version(d.version);
  }
  for (auto &b : c.overrides) {
    check(b.type >= 1 && b.type <= 65535 && types.insert(b.type).second,
          "Invalid or repeated model type");
#ifdef OPENBHD_ENGINE
    static const std::map<int, const char *> catalog = {
#include "items.inc"
    };
    check(catalog.count(b.type), "Unknown world model type " + std::to_string(b.type));
#endif
    check((!b.model.empty() || !b.texture.empty()) &&
              (b.model.empty() || assetName(b.model, ".glb")) &&
              (b.texture.empty() || assetName(b.texture, ".png")),
          "Choose a GLB model or PNG texture using a plain filename");
  }
}
bool ordinary(const Path &file, bool directory = false) {
  std::error_code ec;
  auto s = fs::symlink_status(file, ec);
  if (ec || !(directory ? fs::is_directory(s) : fs::is_regular_file(s)))
    return false;
#ifdef _WIN32
  auto attr = GetFileAttributesW(file.c_str());
  if (attr == INVALID_FILE_ATTRIBUTES || (attr & FILE_ATTRIBUTE_REPARSE_POINT))
    return false;
#endif
  return true;
}
bool present(const Path &file) { return fs::exists(fs::symlink_status(file)); }
Path project(const Path &mission) {
  check(!mission.empty() && lower(mission.extension().u8string()) == ".bms",
        "Save a mission copy first");
  auto file = fs::absolute(mission).lexically_normal();
  check(ordinary(file) && ordinary(file.parent_path(), true),
        "Select a saved mission in a regular project folder");
  return file;
}
Path side(Path file, const string &suffix) {
  file.replace_extension(suffix);
  return file;
}
Bytes read(const Path &file, size_t maximum) {
  check(ordinary(file), "Missing or unsafe project file " + file.filename().u8string());
  auto n = fs::file_size(file);
  check(n <= maximum, "Project file exceeds size limit");
  Bytes data(n);
  std::ifstream stream(file, std::ios::binary);
  check(bool(stream.read(reinterpret_cast<char *>(data.data()), n)) &&
            stream.peek() == EOF,
        "Project file changed while reading");
  return data;
}
Config readConfig(const Path &path) {
  auto data = read(path, 65536);
  return parse(string(data.begin(), data.end()));
}
Path manifest(const Path &folder) {
  check(ordinary(folder, true), "Missing dependency " + folder.filename().u8string());
  auto preferred = folder / (folder.filename().u8string() + ".mod.json");
  if (present(preferred))
    return preferred;
  Path result;
  int count = 0;
  for (auto &entry : fs::directory_iterator(folder)) {
    check(++count <= 4096, "Too many files in project folder");
    auto filename = entry.path().filename().u8string();
    if (filename.size() <= 9 || filename.substr(filename.size() - 9) != ".mod.json")
      continue;
    check(result.empty(), "Ambiguous project. Name its manifest after the folder");
    result = entry.path();
  }
  check(!result.empty(),
        "Missing dependency manifest in " + folder.filename().u8string());
  return result;
}
Path locate(const Path &folder, const string &name) {
  auto dir = folder / "assets";
  if (present(dir)) {
    check(ordinary(dir, true), "Invalid assets folder");
    if (present(dir / name)) {
      check(!present(folder / name), "Duplicate asset " + name);
      return dir / name;
    }
  }
  return folder / name;
}
} // namespace
Config parse(const string &text) {
  check(!text.empty() && text.size() <= 65536);
  Config result;
  try {
    std::array<std::set<string>, 8> keys;
    auto root =
        Json::parse(text, [&](int depth, Json::parse_event_t event, Json &value) {
          check(depth >= 0 && depth < 7);
          if (event == Json::parse_event_t::object_start)
            keys[depth + 1].clear();
          if (event == Json::parse_event_t::key)
            check(keys[depth].insert(value.get<string>()).second,
                  "Duplicate manifest field");
          return true;
        });
    check(root.is_object() && root.size() == 4 && root.at("dependencies").is_array() &&
          root.at("overrides").is_array() && root.at("enabled").is_boolean());
    result.enabled = root.at("enabled").get<bool>();
    result.version = root.at("version").get<string>();
    for (auto &d : root.at("dependencies")) {
      check(d.is_object() && d.size() == 2);
      result.dependencies.push_back(
          {d.at("name").get<string>(), d.at("version").get<string>()});
    }
    for (auto &b : root.at("overrides")) {
      check(b.is_object() && b.size() == 3 && b.at("type").is_number_integer() &&
            b.at("type") >= 1 && b.at("type") <= 65535);
      result.overrides.push_back({b.at("type").get<int>(), b.at("model").get<string>(),
                                  b.at("texture").get<string>()});
    }
  } catch (const Json::exception &) {
    throw std::runtime_error("Malformed project manifest");
  }
  validate(result);
  return result;
}
string encode(const Config &config) {
  validate(config);
  Json d = Json::array(), b = Json::array();
  for (auto &row : config.dependencies)
    d.push_back({{"name", row.name}, {"version", row.version}});
  for (auto &row : config.overrides)
    b.push_back({{"type", row.type}, {"model", row.model}, {"texture", row.texture}});
  return Json{{"version", config.version},
              {"enabled", config.enabled},
              {"dependencies", d},
              {"overrides", b}}
      .dump();
}
Config load(const Path &mission) {
  auto path = side(project(mission), ".mod.json");
  return present(path) ? readConfig(path) : Config{};
}
void save(const Path &mission, const Config &config) {
  auto path = side(project(mission), ".mod.json");
  check(!present(path) || ordinary(path), "Cannot replace a linked manifest");
  writeAtomic(path, encode(config));
}
std::vector<Dependency> dependencies(const Path &mission) {
  auto current = project(mission).parent_path();
  std::vector<Dependency> result;
  int count = 0;
  for (auto &item : fs::directory_iterator(current.parent_path())) {
    check(++count <= 4096, "Workspace contains too many files");
    auto name = item.path().filename().u8string();
    if (!portable(name) || !ordinary(item.path(), true) ||
        lower(name) == lower(current.filename().u8string()))
      continue;
    try {
      auto info = readConfig(manifest(item.path()));
      if (info.enabled)
        result.push_back({name, info.version});
    } catch (const std::runtime_error &) {
      continue;
    }
    check(result.size() <= 256, "Workspace contains too many mod projects");
  }
  std::sort(result.begin(), result.end(),
            [](auto &a, auto &b) { return a.name < b.name; });
  return result;
}
std::vector<string> assets(const Path &mission) {
  auto dir = project(mission).parent_path();
  std::vector<string> result;
  int count = 0;
  for (auto folder : {dir, dir / "assets"}) {
    if (!ordinary(folder, true))
      continue;
    for (auto &item : fs::directory_iterator(folder)) {
      check(++count <= 4096, "Too many project files");
      auto name = item.path().filename().u8string();
      if ((assetName(name, ".png") || assetName(name, ".glb")) && ordinary(item.path()))
        result.push_back(name);
    }
  }
  std::sort(result.begin(), result.end());
  return result;
}
namespace {
struct Resolution {
  Path workspace;
  Result result;
  std::set<string> stack;
  std::map<string, Dependency> seen;
  std::map<int, Replacement> active;
  void visit(const Path &folder, const Config &c) {
    auto name = folder.filename().u8string(), id = lower(name);
    check(!stack.count(id), "Dependency cycle at " + name);
    check(stack.size() < 12 && seen.size() + stack.size() < 32,
          "Too many dependencies");
    stack.insert(id);
    if (c.enabled) {
      for (auto &dep : c.dependencies) {
        auto target = lower(dep.name);
        check(!stack.count(target), "Dependency cycle at " + dep.name);
        auto existing = seen.find(target);
        if (existing != seen.end()) {
          check(existing->second.name == dep.name &&
                    existing->second.version == dep.version,
                "Conflicting dependency " + dep.name);
          continue;
        }
        auto path = workspace / dep.name;
        auto child = readConfig(manifest(path));
        check(child.enabled, "Disabled dependency " + dep.name);
        check(child.version == dep.version,
              dep.name + " requires " + dep.version + ", found " + child.version);
        visit(path, child);
      }
      for (auto &binding : c.overrides) {
        int type = binding.type;
        auto loadAsset = [&](const string &asset) {
          if (asset.empty())
            return Bytes{};
          auto file = locate(folder, asset);
          auto data = read(file, std::min(64 * mib, 96 * mib - result.bytes));
          check(!data.empty(), "Empty asset " + asset);
          result.bytes += data.size();
          return data;
        };
        if (result.owners.count(type))
          result.notes.push_back("Type " + std::to_string(type) + " from " + name +
                                 " replaces the binding from " + result.owners[type]);
        result.owners[type] = name;
        check(result.owners.size() <= 128, "Too many active replacements");
        active[type] = {type, loadAsset(binding.model), loadAsset(binding.texture)};
      }
    }
    stack.erase(id);
    seen[id] = {name, c.version};
    result.order.push_back(seen[id]);
  }
};
Json metadata(const Result &result) {
  Json order = Json::array(), owners = Json::object();
  for (auto &item : result.order)
    order.push_back({{"name", item.name}, {"version", item.version}});
  for (auto &item : result.owners)
    owners[std::to_string(item.first)] = item.second;
  return Json{{"order", order},        {"owners", owners},
              {"notes", result.notes}, {"enabled", result.enabled},
              {"bytes", result.bytes}, {"compiledBytes", result.models.size()}};
}
} // namespace
Result compile(const Path &mission, const Config &config, const std::set<int> &used) {
  auto folder = project(mission).parent_path();
  validate(config);
  Resolution resolved;
  resolved.workspace = folder.parent_path();
  resolved.result.enabled = config.enabled;
  resolved.visit(folder, config);
  std::vector<Replacement> replacements;
  for (auto &entry : resolved.active) {
    if (!used.empty() && !used.count(entry.first))
      resolved.result.notes.push_back("Type " + std::to_string(entry.first) +
                                      " has no placements on this map");
    replacements.push_back(std::move(entry.second));
  }
  if (!replacements.empty())
    resolved.result.models = convert(replacements);
  return std::move(resolved.result);
}
string report(const Result &result) { return metadata(result).dump(); }
namespace {
// ZIP store with UTF-8 paths and a fixed timestamp for reproducible packages.
uint32_t checksum(const Bytes &bytes) {
  static const auto table = []() {
    std::array<uint32_t, 256> t{};
    for (unsigned n = 0; n < t.size(); ++n) {
      unsigned v = n;
      for (int j = 0; j < 8; ++j)
        v = (v >> 1) ^ ((v & 1) ? 0xedb88320u : 0u);
      t[n] = v;
    }
    return t;
  }();
  uint32_t crc = 0xffffffff;
  for (auto v : bytes)
    crc = (crc >> 8) ^ table[(crc ^ v) & 255];
  return crc ^ 0xffffffff;
}
struct Archive {
  struct Entry {
    string name;
    uint32_t offset, crc, length;
  };
  Bytes data;
  std::vector<Entry> entries;
  void shortWord(uint16_t v) {
    data.push_back(v & 255);
    data.push_back(v >> 8);
  }
  void word(uint32_t v) {
    shortWord(v & 65535);
    shortWord(v >> 16);
  }
  void header(const Entry &e) {
    for (int v : {20, 2048, 0, 0, 33})
      shortWord(v);
    word(e.crc);
    word(e.length);
    word(e.length);
    shortWord(e.name.size());
    shortWord(0);
  }
  void add(const string &name, const Bytes &payload) {
    check(data.size() + payload.size() <= 192 * mib && entries.size() < 300,
          "Mission package exceeds limits");
    auto &e = entries.emplace_back(Entry{name, uint32_t(data.size()), checksum(payload),
                                         uint32_t(payload.size())});
    word(0x04034b50);
    header(e);
    data.insert(data.end(), name.begin(), name.end());
    data.insert(data.end(), payload.begin(), payload.end());
  }
  void text(const string &name, const string &value) {
    add(name, Bytes(value.begin(), value.end()));
  }
  void finish() {
    auto pos = data.size();
    for (auto &e : entries) {
      word(0x02014b50);
      shortWord(0x0314);
      header(e);
      shortWord(0);
      shortWord(0);
      shortWord(0);
      word(0100644u << 16);
      word(e.offset);
      data.insert(data.end(), e.name.begin(), e.name.end());
    }
    auto size = data.size() - pos;
    word(0x06054b50);
    word(0);
    shortWord(entries.size());
    shortWord(entries.size());
    word(size);
    word(pos);
    shortWord(0);
  }
};
std::set<string> dialogue(const Bytes &bytes) {
  std::istringstream input(string(bytes.begin(), bytes.end()));
  string line;
  check(bool(std::getline(input, line)) && line == "BHDCINE1",
        "Invalid cinematic sidecar");
  std::set<string> voices;
  while (std::getline(input, line)) {
    check(!line.empty() && line.size() <= 1024);
    auto tabs = std::count(line.begin(), line.end(), '\t');
    check((line.rfind("cue\t", 0) == 0 && tabs == 5) ||
              ((line.rfind("intro\t", 0) == 0 || line.rfind("outro\t", 0) == 0) &&
               tabs == 9),
          "Invalid cinematic row");
    auto end = line.rfind('\t'), start = line.rfind('\t', end - 1);
    auto name = line.substr(start + 1, end - start - 1);
    if (name.empty())
      continue;
    check(assetName(name, ".wav"), "Unsafe dialogue filename");
    voices.insert(name);
    check(voices.size() <= 256);
  }
  return voices;
}
void publish(const Path &output, const Bytes &data) {
  // Linking a completed file fails atomically when a second publisher wins.
  Path temp = output;
  temp += "." + std::to_string(std::random_device{}()) + ".tmp";
  check(!present(temp), "Temporary filename is already in use");
  writeAtomic(temp, data);
  std::error_code ec, cleanup;
  fs::create_hard_link(temp, output, ec);
  fs::remove(temp, cleanup);
  check(!ec,
        "Cannot create package. Check available space, hard link support and version.");
}
} // namespace
Path package(const Path &mission, const string &base, const std::set<int> &used) {
  auto file = project(mission);
  check(base.size() == 4 && (base.substr(0, 2) == "BH" || base.substr(0, 2) == "TS") &&
            base.find_first_not_of("0123456789", 2) == string::npos,
        "Choose the base campaign mission before packaging");
  auto config = load(file);
  check(config.enabled, "Enable the project before exporting");
  auto name = file.stem().u8string();
  check(portable(name), "Save the mission with a plain name before exporting");
  auto output = file.parent_path() / (name + "-" + config.version + ".zip");
  check(!present(output), "Package already exists. Increase the project version");
  auto result = compile(file, config, used);
  Archive zip;
  string prefix = name + "/";
  zip.add(prefix + "mission.bms", read(file, 64 * mib));
  zip.text(prefix + "mission.bms.base", base);
  for (auto suffix : {".wac", ".land", ".ain", ".cine"}) {
    auto path = side(file, suffix);
    if (!present(path))
      continue;
    bool cine = string(suffix) == ".cine";
    auto bytes = read(path, cine ? 256 * 1024 : 64 * mib);
    zip.add(prefix + "mission" + suffix, bytes);
    if (cine) {
      auto folder = path.parent_path() / "voices";
      std::set<string> seen;
      for (auto &voice : dialogue(bytes)) {
        check(ordinary(folder, true) && seen.insert(lower(voice)).second,
              "Duplicate or invalid dialogue path");
        zip.add(prefix + "voices/" + voice, read(folder / voice, 8 * mib));
      }
    }
  }
  if (!result.models.empty())
    zip.add(prefix + "mission.models", result.models);
  auto details = metadata(result);
  details["format"] = 1;
  details["base"] = base;
  details["project"] = name;
  zip.text(prefix + "manifest.json", details.dump());
  zip.text(prefix + "Play.txt",
           "Extract this folder. Use your own installed copy of Black Hawk Down.\nRun "
           "from this folder with your client and game paths.\n\nBHD64 --playtest "
           "\"GAME_FOLDER\" mission.bms --base " +
               base + " --start 1\n");
  zip.finish();
  publish(output, zip.data);
  return output;
}

#endif
} // namespace modding
