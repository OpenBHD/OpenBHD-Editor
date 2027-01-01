// Project tools operate only on the mission copy saved by this session.
template <class Add, class Number> void modTools(Add add, Number number, bool writing) {
  const Json name = {{"type", "string"}, {"maxLength", 96}};
  if (!writing) {
    add("mod_inspect",
        "Read a saved project's manifest, revision and a page of replacement assets.",
        {{"offset", number(0, 4096)}, {"limit", number(1, 32)}});
    add("mod_check",
        "Compile the current replacement set in memory. Return counts and warnings.",
        Json::object());
    return;
  }
  auto array = [](int maximum, Json properties) {
    Json required = Json::array();
    for (const auto &item : properties.items())
      required.push_back(item.key());
    return Json{{"type", "array"},
                {"maxItems", maximum},
                {"items",
                 {{"type", "object"},
                  {"required", required},
                  {"properties", properties},
                  {"additionalProperties", false}}}};
  };
  add("mod_configure",
      "Check and save a complete replacement manifest. Use the revision from "
      "mod_inspect.",
      {{"revision", number(1, 2147483647)},
       {"version", name},
       {"enabled", {{"type", "boolean"}}},
       {"dependencies", array(16, {{"name", name}, {"version", name}})},
       {"overrides",
        array(128, {{"type", number(1, 65535)}, {"model", name}, {"texture", name}})}},
      {"revision", "version", "enabled", "dependencies", "overrides"});
  add("mod_package",
      "Write a versioned ZIP beside the saved mission. Refuse overwrites.",
      Json::object());
}
struct ProjectSession {
  string snapshot;
  fs::path current;
  int revision = 0;
  void observe(const fs::path &file, const string &data) {
    if (current != file || snapshot != data) {
      check(revision < 2147483647);
      ++revision;
      current = file;
      snapshot = data;
    }
  }
  Json call(const fs::path &workspace, Editor &app, const string &command, Json args) {
    const auto &file = app.path;
    check(!file.empty() && file.parent_path().parent_path() == workspace);
    assets::directory(file.parent_path());
    auto config = modding::load(file);
    auto text = modding::encode(config);
    if (command == "mod_inspect") {
      observe(file, text);
      auto files = modding::assets(file);
      size_t offset = args.value("offset", 0), limit = args.value("limit", 16);
      Json page = Json::array();
      for (size_t i = offset; i < files.size() && page.size() < limit; ++i)
        page.push_back(files[i]);
      return {{"revision", revision},
              {"config", Json::parse(text)},
              {"assets", page},
              {"assetCount", files.size()}};
    }
    std::set<int> used;
    for (auto &o : app.doc.objects())
      used.insert(o.type);
    if (command == "mod_package") {
      check(!app.dirty());
      auto out = modding::package(file, app.base, used);
      return {{"file", out.filename().u8string()}, {"bytes", fs::file_size(out)}};
    }
    bool writing = command == "mod_configure";
    if (writing) {
      check(current == file && text == snapshot && args.at("revision") == revision);
      args.erase("revision");
      config = modding::parse(args.dump());
    }
    auto result = modding::compile(file, config, used);
    if (writing && modding::encode(config) != text) {
      modding::save(file, config);
      observe(file, modding::encode(config));
    }
    Json notes = Json::array();
    for (auto &note : result.notes)
      if (notes.size() < 8)
        notes.push_back(note);
    return {{"revision", revision},
            {"compiledBytes", result.models.size()},
            {"replacements", result.owners.size()},
            {"notes", notes},
            {"noteCount", result.notes.size()}};
  }
};
