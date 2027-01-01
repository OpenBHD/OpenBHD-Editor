#include "history.hpp"
#include "atomic.hpp"
#include <SDL3/SDL.h>
#include <algorithm>
#include <charconv>
#include <fstream>
#include <set>
#include <sstream>
#include <stdexcept>
#include <string_view>
namespace editor {
namespace {
namespace fs = std::filesystem;
using std::string;
constexpr const char *companions[] = {".wac",    ".land",      ".compounds",
                                      ".ain",    ".mod.json",  ".cine",
                                      ".voices", ".animations"};
constexpr size_t maxFile = 64 * 1024 * 1024, maxTotal = 256 * 1024 * 1024;
constexpr char branch[] = "refs/heads/mission";
void require(bool condition, const char *why = "Invalid mission history") {
  if (!condition)
    throw std::runtime_error(why);
}
string lower(string value) {
  for (auto &ch : value)
    if (ch >= 'A' && ch <= 'Z')
      ch += 32;
  return value;
}
bool oid(const string &s) {
  return s.size() == 40 && s.find_first_not_of("0123456789abcdef") == string::npos;
}
string digest(string s) {
  if (!s.empty() && s.back() == '\n')
    s.pop_back();
  require(oid(s));
  return s;
}
void safeName(const string &s) {
  require(!s.empty() && s.size() <= 190 && s.front() != '.' && s.back() != ' ' &&
              s.back() != '.' && s.find_first_of("\\/:*?\"<>|") == string::npos &&
              std::none_of(s.begin(), s.end(),
                           [](unsigned char c) { return c < 32 || c == 127; }),
          "Unsupported history filename");
  auto stem = lower(s.substr(0, s.find('.')));
  require(stem != "con" && stem != "aux" && stem != "prn" && stem != "nul" &&
          !(stem.size() == 4 &&
            (stem.substr(0, 3) == "com" || stem.substr(0, 3) == "lpt") &&
            stem[3] >= '0' && stem[3] <= '9'));
}
bool ordinary(const fs::path &path, bool folder) {
  std::error_code ec;
  auto status = fs::symlink_status(path, ec);
  if (ec || !(folder ? fs::is_directory(status) : fs::is_regular_file(status)))
    return false;
#ifdef _WIN32
  auto attr = GetFileAttributesW(path.c_str());
  if (attr == INVALID_FILE_ATTRIBUTES || (attr & FILE_ATTRIBUTE_REPARSE_POINT))
    return false;
#endif
  return true;
}
void privateDirectory(const fs::path &dir) {
  if (fs::create_directory(dir))
    fs::permissions(dir, fs::perms::owner_all, fs::perm_options::replace);
  require(ordinary(dir, true), "History requires a private directory");
}
string gitProgram() {
#ifdef _WIN32
  // Never search the current project for an executable.
  for (auto name : {"ProgramW6432", "ProgramFiles", "LOCALAPPDATA"}) {
    auto root = SDL_getenv(name);
    if (!root)
      continue;
    auto folder = fs::u8path(root);
    if (string(name) == "LOCALAPPDATA")
      folder /= "Programs";
    auto exe = folder / "Git" / "cmd" / "git.exe";
    if (exe.is_absolute() && ordinary(exe, false))
      return exe.u8string();
  }
  throw std::runtime_error("Install Git for Windows to use local history");
#else
  return "/usr/bin/git";
#endif
}
struct Command {
  SDL_PropertiesID props = SDL_CreateProperties();
  SDL_Environment *env = SDL_CreateEnvironment(false);
  SDL_Process *process = nullptr;
  bool finished = false;
  ~Command() {
    if (process) {
      if (!finished) {
        SDL_KillProcess(process, true);
        SDL_WaitProcess(process, true, nullptr);
      }
      SDL_DestroyProcess(process);
    }
    if (env)
      SDL_DestroyEnvironment(env);
    if (props)
      SDL_DestroyProperties(props);
  }
  void set(const char *name, const char *value) {
    require(SDL_SetEnvironmentVariable(env, name, value, true), "Cannot isolate Git");
  }
  string execute(const std::vector<string> &args, const string &input, size_t bound,
                 bool missing) {
    require(env && props);
    std::vector<const char *> argv;
    for (auto &arg : args)
      argv.push_back(arg.c_str());
    argv.push_back(nullptr);
    set("LC_ALL", "C");
    set("GIT_CONFIG_NOSYSTEM", "1");
    set("GIT_ATTR_NOSYSTEM", "1");
    set("GIT_TERMINAL_PROMPT", "0");
    set("GIT_NO_LAZY_FETCH", "1");
    set("GIT_ALLOW_PROTOCOL", "");
    set("GIT_AUTHOR_NAME", "OpenBHD Editor");
    set("GIT_COMMITTER_NAME", "OpenBHD Editor");
    set("GIT_AUTHOR_EMAIL", "editor@localhost.invalid");
    set("GIT_COMMITTER_EMAIL", "editor@localhost.invalid");
#ifdef _WIN32
    set("GIT_CONFIG_GLOBAL", "NUL");
    for (auto name : {"SystemRoot", "TEMP", "TMP", "WINDIR"})
      if (auto v = SDL_getenv(name))
        set(name, v);
#else
    set("GIT_CONFIG_GLOBAL", "/dev/null");
    set("PATH", "/usr/bin:/bin");
#endif
    require(SDL_SetPointerProperty(props, SDL_PROP_PROCESS_CREATE_ARGS_POINTER,
                                   argv.data()) &&
            SDL_SetPointerProperty(props, SDL_PROP_PROCESS_CREATE_ENVIRONMENT_POINTER,
                                   env) &&
            SDL_SetNumberProperty(props, SDL_PROP_PROCESS_CREATE_STDIN_NUMBER,
                                  input.empty() ? SDL_PROCESS_STDIO_NULL
                                                : SDL_PROCESS_STDIO_APP) &&
            SDL_SetNumberProperty(props, SDL_PROP_PROCESS_CREATE_STDOUT_NUMBER,
                                  SDL_PROCESS_STDIO_APP) &&
            SDL_SetNumberProperty(props, SDL_PROP_PROCESS_CREATE_STDERR_NUMBER,
                                  SDL_PROCESS_STDIO_NULL));
    process = SDL_CreateProcessWithProperties(props);
    require(process, "Cannot run Git. Install Git to use local history.");
    auto output = SDL_GetProcessOutput(process);
    auto pipe = input.empty() ? nullptr : SDL_GetProcessInput(process);
    require(output && (pipe || input.empty()));
    string result;
    size_t sent = 0;
    int exitCode = 0;
    auto start = SDL_GetTicks();
    char block[32768];
    for (;;) {
      require(SDL_GetTicks() - start < 15000, "Git operation timed out");
      size_t written = 0;
      if (pipe) {
        written = SDL_WriteIO(pipe, input.data() + sent, input.size() - sent);
        sent += written;
        require(written || SDL_GetIOStatus(pipe) == SDL_IO_STATUS_NOT_READY,
                "Git rejected input");
        if (sent == input.size()) {
          SDL_CloseIO(pipe);
          pipe = nullptr;
        }
      }
      size_t got = SDL_ReadIO(output, block, sizeof block);
      require(result.size() + got <= bound, "History data exceeds limits");
      result.append(block, got);
      if (!got) {
        if (!finished)
          finished = SDL_WaitProcess(process, false, &exitCode);
        if (finished && SDL_GetIOStatus(output) == SDL_IO_STATUS_EOF)
          break;
        require(SDL_GetIOStatus(output) != SDL_IO_STATUS_ERROR,
                "Cannot read Git output");
        if (!written)
          SDL_Delay(1);
      }
    }
    if (missing && exitCode == 1)
      return {};
    require(exitCode == 0 && sent == input.size(),
            "Local Git operation failed. Check permissions and free space.");
    return result;
  }
};
} // namespace
std::string History::run(std::vector<string> args, const string &input, size_t maximum,
                         bool missing) const {
  require(!repository.empty(), "Open mission history first");
  require(!fs::exists(fs::symlink_status(repository.parent_path() / "disabled")),
          "History hooks are disabled");
  std::vector<string> base{gitProgram(),
                           "--no-pager",
                           "--no-replace-objects",
                           "--git-dir=" + repository.u8string(),
                           "-c",
                           "core.hooksPath=" +
                               (repository.parent_path() / "disabled").u8string(),
                           "-c",
                           "core.fsmonitor=false",
                           "-c",
                           "gc.auto=0",
                           "-c",
                           "maintenance.auto=false",
                           "-c",
                           "commit.gpgSign=false"};
  base.insert(base.end(), args.begin(), args.end());
  Command cmd;
  return cmd.execute(base, input, maximum, missing);
}
void History::open(const Path &prefs, const Path &file,
                   const std::vector<Path> &assets) {
  require(!prefs.empty() && !file.empty() && ordinary(file, false) &&
              lower(file.extension().u8string()) == ".bms",
          "Save the mission before opening history");
  require(assets.size() <= 64, "Choose at most 64 assets");
  History next;
  next.mission = fs::canonical(file);
  safeName(next.mission.filename().u8string());
  next.tracked = {next.mission.filename().u8string(),
                  next.mission.filename().u8string() + ".base"};
  for (auto suffix : companions)
    next.tracked.push_back(next.mission.stem().u8string() + suffix);
  std::set<string> seen;
  for (auto &key : next.tracked)
    seen.insert(lower(key));
  for (auto asset : assets) {
    if (asset.is_relative())
      asset = next.mission.parent_path() / asset;
    auto rel = asset.lexically_relative(next.mission.parent_path());
    require((rel.parent_path().empty() || rel.parent_path() == "assets") &&
                ordinary(asset, false),
            "Choose an asset in the mission folder");
    auto key =
        (rel.parent_path().empty() ? "" : "assets@") + asset.filename().u8string();
    require(next.relative(key) == rel && seen.insert(lower(key)).second,
            "Invalid or duplicate asset");
    next.tracked.push_back(key);
  }
  auto root = fs::canonical(prefs.parent_path()) / "history";
  privateDirectory(root);
  require(!fs::exists(fs::symlink_status(root / "disabled")));
  next.repository = root / "uninitialized";
  auto identity = digest(
      next.run({"hash-object", "--no-filters", "--stdin"}, next.mission.u8string()));
  next.repository = root / (identity + ".git");
  // Publish a complete repository. A second editor can win the rename,
  // but neither editor will see another process halfway through git init.
  if (!fs::exists(fs::symlink_status(next.repository))) {
    auto destination = next.repository;
    next.repository += "." + std::to_string(std::random_device{}()) + ".init";
    require(fs::create_directory(next.repository),
            "Cannot create history staging folder");
    struct Staging {
      fs::path folder;
      ~Staging() {
        if (!folder.empty()) {
          std::error_code ec;
          fs::remove_all(folder, ec);
        }
      }
    } stage{next.repository};
    fs::permissions(next.repository, fs::perms::owner_all, fs::perm_options::replace);
    next.run({"init", "--quiet", "--bare", "--template=", "--object-format=sha1",
              "--initial-branch=mission"});
    std::error_code ec;
    fs::rename(next.repository, destination, ec);
    if (!ec)
      stage.folder.clear();
    else
      require(ordinary(destination, true), "Cannot initialize mission history");
    next.repository = destination;
  }
  require(ordinary(next.repository, true), "History requires a private directory");
  for (auto path : {"objects", "refs", "refs/heads"})
    require(ordinary(next.repository / path, true));
  for (auto path : {"HEAD", "config"})
    require(ordinary(next.repository / path, false));
  *this = std::move(next);
}
History::Path History::relative(const string &key) const {
  auto end =
      tracked.begin() + std::min<size_t>(2 + std::size(companions), tracked.size());
  if (std::find(tracked.begin(), end, key) != end)
    return fs::u8path(key);
  bool voice = key.rfind("voices@", 0) == 0;
  bool folder = voice || key.rfind("assets@", 0) == 0;
  auto name = folder ? key.substr(7) : key;
  safeName(name);
  auto ext = lower(fs::u8path(name).extension().u8string());
  require(ext == ".png" || ext == ".tga" || ext == ".bmp" || ext == ".glb" ||
              ext == ".obj" || ext == ".stl" || ext == ".ply" || ext == ".wav",
          "Unsupported mod asset");
  if (voice) {
    require(ext == ".wav" && name.size() <= 52 && name.size() > 4);
    return Path("voices") / fs::u8path(name);
  }
  return (folder ? Path("assets") : Path{}) / fs::u8path(name);
}
History::Tree History::working(bool store) const {
  Tree result;
  size_t total = 0;
  auto files = tracked;
  // Collect only referenced dialogue, never enumerate a project or
  // installation.
  auto cine = fs::path(mission).replace_extension(".cine");
  if (fs::exists(fs::symlink_status(cine))) {
    require(ordinary(cine, false) && fs::file_size(cine) <= 256 * 1024,
            "Invalid cinematic sidecar");
    std::ifstream input(cine, std::ios::binary);
    string data(fs::file_size(cine), '\0');
    require(data.size() <= 256 * 1024 && bool(input.read(data.data(), data.size())));
    std::istringstream lines(data);
    string line;
    require(bool(std::getline(lines, line)) && line == "BHDCINE1");
    std::set<string> voices;
    while (std::getline(lines, line)) {
      auto end = line.rfind('\t');
      require(end != string::npos && end > 0);
      auto start = line.rfind('\t', end - 1);
      require(start != string::npos);
      auto voice = line.substr(start + 1, end - start - 1);
      if (!voice.empty())
        voices.insert("voices@" + voice);
      require(voices.size() <= 256);
    }
    files.insert(files.end(), voices.begin(), voices.end());
  }
  for (auto &key : files) {
    auto rel = relative(key);
    auto file = mission.parent_path() / rel;
    if (!rel.parent_path().empty())
      require(ordinary(file.parent_path(), true),
              "Asset folder is not a regular directory");
    if (!fs::exists(fs::symlink_status(file)) && file != mission &&
        rel.parent_path() != "voices")
      continue;
    require(ordinary(file, false), "History only accepts regular files");
    auto size = fs::file_size(file);
    require(size <= maxFile && size <= maxTotal - total,
            "Mission history size limit exceeded");
    total += size;
    std::vector<string> args{"hash-object", "--no-filters"};
    if (store)
      args.push_back("-w");
    args.insert(args.end(), {"--", file.u8string()});
    result.emplace(key, digest(run(args)));
  }
  require(!result.empty(), "No mission files");
  return result;
}
std::vector<History::Revision> History::list() const {
  auto ref = run({"rev-parse", "--verify", "--quiet", branch}, {}, 128, true);
  if (ref.empty())
    return {};
  auto entries = run(
      {"log", "--no-show-signature", "-100", "--format=%H%x00%at%x00%s", digest(ref)});
  std::vector<Revision> versions;
  size_t start = 0;
  while (start < entries.size()) {
    size_t a = entries.find('\0', start), b = entries.find('\0', a + 1),
           c = entries.find('\n', b + 1);
    require(a == start + 40 && a < b && b < c && c != string::npos);
    Revision row{entries.substr(start, 40), entries.substr(b + 1, c - b - 1), 0};
    require(oid(row.id) && row.message.size() <= 160);
    auto parsed =
        std::from_chars(entries.data() + a + 1, entries.data() + b, row.timestamp);
    require(parsed.ec == std::errc{} && parsed.ptr == entries.data() + b);
    versions.push_back(std::move(row));
    start = c + 1;
  }
  return versions;
}
History::Tree History::snapshot(const string &id) const {
  require(oid(id), "Invalid revision");
  auto versions = list();
  require(std::any_of(versions.begin(), versions.end(),
                      [&](auto &v) { return v.id == id; }),
          "Unknown revision");
  auto text = run({"ls-tree", "-z", id});
  Tree result;
  for (size_t i = 0; i < text.size();) {
    auto end = text.find('\0', i);
    require(end != string::npos && end > i + 53 &&
            text.compare(i, 12, "100644 blob ") == 0 && text[i + 52] == '\t');
    auto key = text.substr(i + 53, end - i - 53);
    auto object = text.substr(i + 12, 40);
    relative(key);
    require(oid(object) && result.size() < 336 && result.emplace(key, object).second);
    i = end + 1;
  }
  require(result.count(mission.filename().u8string()) == 1);
  return result;
}
string History::commit(const string &message,
                       const std::optional<string> &expectedHead) {
  require(!message.empty() && message.size() <= 160 &&
              message.find_first_not_of(' ') != string::npos &&
              std::none_of(message.begin(), message.end(),
                           [](unsigned char c) { return c < 32 || c == 127; }),
          "Enter a single-line message of up to 160 bytes");
  auto ref = run({"rev-parse", "--verify", "--quiet", branch}, {}, 128, true);
  auto old = ref.empty() ? string(40, '0') : digest(ref);
  constexpr auto stale = "History changed in another editor. Reopen history to review "
                         "the latest checkpoint.";
  require(!expectedHead || *expectedHead == (ref.empty() ? string{} : old), stale);
  auto files = working(true);
  string tree;
  for (auto &[key, blob] : files) {
    tree += "100644 blob " + blob + "\t" + key;
    tree.push_back('\0');
  }
  std::vector<string> treeArgs;
  treeArgs.emplace_back("mktree");
  treeArgs.emplace_back("-z");
  auto root = digest(run(treeArgs, tree));
  std::vector<string> args{"commit-tree", root};
  if (!ref.empty()) {
    require(digest(run({"rev-parse", old + "^{tree}"})) != root,
            "No changes since the last revision");
    args.emplace_back("-p");
    args.push_back(old);
  }
  auto revision = digest(run(args, message + "\n"));
  // Reject a mix of sidecars from different saves. update-ref then guards
  // the separate race between two writers sharing the same parent.
  require(files == working(false),
          "Mission files changed while saving history. Retry the checkpoint.");
  try {
    run({"update-ref", "--no-deref", branch, revision, old});
  } catch (const std::runtime_error &) {
    require(ref == run({"rev-parse", "--verify", "--quiet", branch}, {}, 128, true),
            stale);
    throw;
  }
  return revision;
}
std::vector<string> History::compare(const string &id, const string &other) const {
  auto from = snapshot(id);
  auto to = other.empty() ? working(false) : snapshot(other);
  std::vector<string> result;
  for (auto &[key, hash] : from) {
    auto found = to.find(key);
    auto name = relative(key).generic_u8string();
    if (found == to.end())
      result.push_back("Removed " + name);
    else if (found->second != hash)
      result.push_back("Changed " + name);
  }
  for (auto &[key, hash] : to)
    if (!from.count(key))
      result.push_back("Added " + relative(key).generic_u8string());
  return result;
}
History::Path History::restore(const string &id) const {
  auto files = snapshot(id);
  auto destination = mission.parent_path() / fs::u8path(mission.stem().u8string() +
                                                        "-restore-" + id.substr(0, 10));
  require(fs::create_directory(destination), "Restore folder already exists");
  try {
    size_t total = 0;
    for (auto &[key, hash] : files) {
      auto rel = relative(key);
      auto target = destination / rel;
      if (!rel.parent_path().empty())
        privateDirectory(target.parent_path());
      require(!fs::exists(fs::symlink_status(target)) && ordinary(destination, true));
      auto data =
          run({"cat-file", "blob", hash}, {}, std::min(maxFile, maxTotal - total));
      total += data.size();
      writeAtomic(target, data);
    }
  } catch (...) {
    std::error_code error;
    fs::remove_all(destination, error);
    throw;
  }
  return destination / mission.filename();
}
} // namespace editor
