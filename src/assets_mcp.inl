#include "model_recipe.inl"
// Private editing sessions only. Every request gets fresh model or media state.
template <class Add, class Number>
void assetTools(Add add, Number number, bool writing) {
  const Json source = {{"type", "string"}, {"maxLength", 52}};
  auto frame = number(0, 3600), face = number(0, 99999);
  if (!writing) {
#ifdef OPENBHD_ASSIMP
    const char *formats = "OBJ or FBX";
#else
    const char *formats = "OBJ";
#endif
    add("asset_inspect",
        string("Inspect an ") + formats +
            " filename in inputs or a previous export folder name. Optional face index "
            "and frame.",
        {{"source", source},
         {"face", face},
         {"frame", frame},
         {"offset", number(0, 2048)},
         {"limit", number(1, 64)}},
        {"source"});
#if SDL_VERSION_ATLEAST(3, 4, 0)
    add("asset_capture",
        string("Preview ") + formats +
            ", BMP, TGA or PCM WAV in the local editor. Returns a PNG without playing "
            "sound.",
        {{"source", source}}, {"source"});
#endif
    return;
  }
  auto toggle = Json{{"type", "boolean"}}, real = number(-100000, 100000, "number");
  Json scale = {{"type", "number"}, {"minimum", .05}, {"maximum", 20}};
  add("asset_material",
      "Generate albedo, height, normal, roughness, metalness and packed ORM from a BMP "
      "or TGA into a new folder.",
      {{"source", source},
       {"name", source},
       {"roughness", number(5, 100)},
       {"metalness", number(0, 100)},
       {"relief", number(0, 32)},
       {"contrast", number(-100, 100)},
       {"heightSource", number(0, 4)},
       {"metalMask", number(0, 2)},
       {"tile", toggle},
       {"directX", toggle},
       {"invert", toggle}},
      {"source", "name"});
  Json key = {{"type", "object"},
              {"additionalProperties", false},
              {"required", {"frame"}},
              {"properties",
               {{"frame", frame},
                {"x", real},
                {"y", real},
                {"z", real},
                {"yaw", real},
                {"rotateX", real},
                {"rotateY", real},
                {"curve", {{"type", "string"}, {"enum", {"linear", "smooth", "hold"}}}},
                {"scale", scale}}}};
  add("asset_export",
      "Choose source, primitive or parts. Parts use XYZ size and position in metres, "
      "rotation in degrees, count with XYZ step or Z orbit per copy. Lathe profile "
      "uses unit radius-height pairs. UV is [u0,v0,u1,v1]. Write OBJ. glb=true also writes a static GLB replacement. "
      "Material is linear "
      "R,G,B,roughness,metalness. "
      "Keys replace the rigid track. Default 200 frames at 20 fps. Specify face with "
      "operation.",
      {{"name", {{"type", "string"}, {"pattern", "^[A-Za-z0-9_-]{1,48}$"}}},
       {"source", source},
       {"parts", recipe::schema(number)},
       {"glb", toggle},
       {"primitive",
        {{"type", "string"}, {"enum", {"cube", "plane", "cylinder", "sphere"}}}},
       {"operation",
        {{"type", "string"}, {"enum", {"reverse", "erase", "extrude", "subdivide"}}}},
       {"face", face},
       {"scale", scale},
       {"mirror", toggle},
       {"swapYZ", toggle},
       {"flip", toggle},
       {"center", toggle},
       {"material",
        {{"type", "array"},
         {"minItems", 5},
         {"maxItems", 5},
         {"items", number(0, 1, "number")}}},
       {"end", number(1, 3600)},
       {"fps", number(1, 60)},
       {"keys", {{"type", "array"}, {"maxItems", 2048}, {"items", key}}}},
      {"name"});
}

namespace assets {
void require(bool ok) {
  if (!ok)
    throw std::runtime_error("Invalid asset operation");
}
string lower(string name) {
  for (auto &c : name)
    if (c >= 'A' && c <= 'Z')
      c += 'a' - 'A';
  return name;
}
void token(const string &value) {
  require(!value.empty() && value.size() <= 48 &&
          value.find_first_not_of(
              "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789_-") ==
              string::npos);
  auto s = lower(value);
  require(s != "con" && s != "prn" && s != "nul" && s != "aux" &&
          !(s.size() == 4 && (s.substr(0, 3) == "com" || s.substr(0, 3) == "lpt") &&
            s[3] >= '0' && s[3] <= '9'));
}
void unlinked(const fs::path &file) {
  require(!fs::is_symlink(fs::symlink_status(file)) && fs::canonical(file) == file);
#ifdef _WIN32
  auto flags = GetFileAttributesW(file.c_str());
  require(flags != INVALID_FILE_ATTRIBUTES && !(flags & FILE_ATTRIBUTE_REPARSE_POINT));
#endif
}
void directory(const fs::path &dir) {
  unlinked(dir);
  require(fs::is_directory(dir));
#ifndef _WIN32
  using P = fs::perms;
  require((fs::status(dir).permissions() & (P::group_write | P::others_write)) ==
          P::none);
#endif
}
fs::path resolve(const fs::path &workspace, const string &source, bool media) {
  auto dot = source.find('.');
  token(source.substr(0, dot));
  fs::path dir = workspace / "inputs", file;
  if (dot == string::npos) {
    require(lower(source) != "inputs");
    dir = workspace / source;
    file = dir / "model.obj";
  } else {
    string ext = lower(source.substr(dot));
    require(ext == ".obj" || ext == ".fbx" ||
            (media && (ext == ".bmp" || ext == ".tga" || ext == ".wav")));
    file = dir / source;
  }
  directory(dir);
  unlinked(file);
  require(fs::is_regular_file(file) && fs::hard_link_count(file) == 1 &&
          fs::file_size(file) <= 64 * 1024 * 1024);
  return file;
}
Json vector(model::Vec v) { return Json::array({v.x, v.y, v.z}); }
Json inspect(const model::Mesh &mesh, const model::Edit &edit, const Json &args) {
  Json keys = Json::array();
  // Return a bounded page even for clips with thousands of keys.
  size_t offset = args.value("offset", 0u), limit = args.value("limit", 16u), i = 0;
  constexpr const char *curve[] = {"linear", "smooth", "hold"};
  for (const auto &[frame, pose] : edit.keys) {
    if (i++ < offset)
      continue;
    if (keys.size() == limit)
      break;
    keys.push_back({{"frame", frame},
                    {"x", pose[0]},
                    {"y", pose[1]},
                    {"z", pose[2]},
                    {"yaw", pose[3]},
                    {"scale", pose[4]},
                    {"rotateX", pose[5]},
                    {"rotateY", pose[6]},
                    {"curve", curve[edit.curve(frame)]}});
  }
  Json result = {{"triangles", mesh.corners.size() / 3},
                 {"uv", mesh.uv},
                 {"center", vector(mesh.center)},
                 {"extent", mesh.extent},
                 {"material", edit.material},
                 {"keys", keys},
                 {"keyCount", edit.keys.size()},
                 {"end", edit.end},
                 {"fps", edit.fps}};
  if (offset + keys.size() < edit.keys.size())
    result["next"] = offset + keys.size();
  if (args.contains("frame")) {
    require(args.at("frame").get<int>() <= edit.end);
    auto p = model::sample(edit, args.at("frame"));
    result["pose"] = {p[0], p[1], p[2], p[3], p[4]};
    result["rotateX"] = p[5];
    result["rotateY"] = p[6];
  }
  if (args.contains("face")) {
    size_t offset = args.at("face").get<size_t>() * 3;
    Json points = Json::array();
    for (size_t i = 0; i < 3; ++i) {
      const auto &p = mesh.corners.at(offset + i);
      points.push_back({{"position", vector(p.p)},
                        {"normal", vector(p.n)},
                        {"uv", p.uv ? Json::array({p.u, p.v}) : Json(nullptr)}});
    }
    result["corners"] = std::move(points);
  }
  return result;
}
Json exportModel(const fs::path &workspace, const Json &args, const model::Mesh &source,
                 model::Edit edit) {
  string name = args.at("name");
  token(name);
  require(lower(name) != "inputs" &&
          args.contains("operation") == args.contains("face"));
  const std::map<string, model::Operation> operations = {
      {"cube", model::Cube},       {"sphere", model::Sphere},
      {"plane", model::Plane},     {"cylinder", model::Cylinder},
      {"reverse", model::Reverse}, {"erase", model::Erase},
      {"extrude", model::Extrude}, {"subdivide", model::Subdivide}};
  size_t instances = 0;
  model::Mesh changed;
  auto mesh = &source;
  if (args.contains("parts")) {
    changed = recipe::compose(args.at("parts"), instances);
    mesh = &changed;
  } else if (args.contains("primitive")) {
    changed = model::changed({}, -1, operations.at(args.at("primitive")));
    mesh = &changed;
  }
  if (args.contains("operation")) {
    changed =
        model::changed(*mesh, args.at("face"), operations.at(args.at("operation")));
    mesh = &changed;
  }
  edit.mirror = args.value("mirror", false);
  edit.flip = args.value("flip", false);
  edit.center = args.value("center", false);
  edit.swapYZ = args.value("swapYZ", false);
  edit.scale = args.value("scale", 1.);
  if (args.contains("material"))
    args.at("material").get_to(edit.material);
  edit.end = args.value("end", edit.end);
  edit.fps = args.value("fps", edit.fps);
  if (args.contains("keys")) {
    edit.easing.clear();
    edit.keys.clear();
    for (auto &k : args.at("keys")) {
      model::Pose p{k.value("x", 0.),      k.value("y", 0.),     k.value("z", 0.),
                    k.value("yaw", 0.),    k.value("scale", 1.), k.value("rotateX", 0.),
                    k.value("rotateY", 0.)};
      auto curve = k.value("curve", string("linear"));
      edit.easing[k.at("frame").get<int>()] = curve == "smooth" ? 1
                                              : curve == "hold" ? 2
                                                                : 0;
      require(edit.keys.emplace(k.at("frame").get<int>(), p).second);
    }
  }
  require(edit.keys.empty() || edit.keys.rbegin()->first <= edit.end);
  auto dir = workspace / name, file = dir / "model.obj";
  require(fs::create_directory(dir));
  bool wrote = false;
  try {
#ifndef _WIN32
    fs::permissions(dir, fs::perms::owner_all);
#endif
    directory(dir);
    model::writeObj(file, *mesh, edit);
    wrote = true;
    model::Edit saved;
    auto output = model::readObj(file, saved);
    Json summary = inspect(output, saved, Json::object());
    if (instances) {
      summary["parts"] = args.at("parts").size();
      summary["instances"] = instances;
    }
    if (args.value("glb", false)) {
      auto binary = model::staticGlb(output, saved);
      summary["glb"] = name + "/model.glb";
      writeAtomic(dir / "model.glb", binary);
    }
    summary["source"] = name;
    summary["file"] = name + "/model.obj";
    return summary;
  } catch (...) {
    std::error_code ec;
    if (wrote) {
      fs::remove(file, ec);
      fs::remove(dir / "model.glb", ec);
    }
    fs::remove(dir, ec);
    throw;
  }
}
} // namespace assets
Json assetCall(const fs::path &workspace, const string &name, const Json &args) {
  assets::directory(workspace);
  if (name == "asset_material") {
    auto path = assets::resolve(workspace, args.at("source"), true);
    auto ext = assets::lower(path.extension().u8string());
    assets::require(ext == ".tga" || ext == ".bmp");
    string token = args.at("name");
    assets::token(token);
    assets::require(assets::lower(token) != "inputs");
    TexturePanel panel;
    panel.open(path);
    panel.exportMaterial(workspace / token, args.value("roughness", 60),
                         args.value("metalness", 0), args.value("relief", 4),
                         args.value("contrast", 50), args.value("heightSource", 0),
                         args.value("metalMask", 0), args.value("tile", true),
                         args.value("directX", false), args.value("invert", false));
    Json result = {{"folder", token},
                   {"maps",
                    {"albedo.tga", "normal.tga", "roughness.tga", "height.tga",
                     "metalness.tga", "orm.tga"}}};
    return {{"type", "text"}, {"text", result.dump()}};
  }
  ModelViewer viewer;
  if (args.contains("source")) {
    auto path = assets::resolve(workspace, args.at("source"), name == "asset_capture");
#if SDL_VERSION_ATLEAST(3, 4, 0)
    if (name == "asset_capture") {
      Canvas c{1024, 640, std::vector<uint32_t>(1024 * 640)};
      auto ext = assets::lower(path.extension().u8string());
      if (ext == ".wav") {
        AudioPanel panel;
        panel.open(path);
        panel.draw(c, colors[0]);
      } else if (ext == ".bmp" || ext == ".tga") {
        TexturePanel panel;
        panel.open(path);
        panel.draw(c, colors[0]);
      } else {
        viewer.importFile(path);
        viewer.draw(c, colors[0]);
      }
      return pngFrame(std::move(c));
    }
#endif
    viewer.importFile(path);
  }
  Json result;
  if (name == "asset_inspect")
    result = assets::inspect(viewer.assetMesh(), viewer.assetEdit(), args);
  else {
    assets::require(name == "asset_export" && args.contains("source") +
                                                      args.contains("primitive") +
                                                      args.contains("parts") ==
                                                  1);
    result =
        assets::exportModel(workspace, args, viewer.assetMesh(), viewer.assetEdit());
  }
  return {{"type", "text"}, {"text", result.dump()}};
}
