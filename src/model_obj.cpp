#include "model_obj.hpp"
#include "atomic.hpp"
#include <algorithm>
#include <charconv>
#include <cmath>
#include <fstream>
#include <iomanip>
#include <locale>
#include <sstream>

namespace model {
namespace {
constexpr size_t maxCorners = 300000;
constexpr size_t maxFile = 64 * 1024 * 1024;

void require(bool ok, const char *message = "Invalid OBJ data") {
  if (!ok)
    throw std::runtime_error(message);
}
void extension(const std::filesystem::path &file) {
  auto ext = file.extension().u8string();
  for (char &c : ext)
    if (c >= 'A' && c <= 'Z')
      c += 'a' - 'A';
  require(ext == ".obj", "Choose a Wavefront OBJ file");
}
double read(std::istream &in) {
  double n;
  require(bool(in >> n) && std::abs(n) <= 100000,
          "Invalid or oversized OBJ coordinate");
  return n;
}
int index(std::string_view token, size_t count) {
  int n = 0;
  const auto end = token.data() + token.size();
  auto r = std::from_chars(token.data(), end, n);
  require(r.ec == std::errc{} && end == r.ptr && n != 0, "Invalid OBJ index");
  int i = n > 0 ? n - 1 : int(count) + n;
  require(i >= 0 && size_t(i) < count, "Missing OBJ vertex, normal or UV");
  return i;
}
Vec cross(Vec a, Vec b) {
  return {a.y * b.z - a.z * b.y, a.z * b.x - a.x * b.z, a.x * b.y - a.y * b.x};
}
Vec normalized(Vec a) {
  double magnitude = std::hypot(a.x, a.y, a.z);
  require(magnitude > 1e-12, "Zero normal or degenerate triangle");
  return a * (1 / magnitude);
}

struct Ref {
  int vertex, uv = -1, normal = -1;
};
struct Reader {
  std::vector<Vec> points, coords, normals;
  Mesh mesh;
  std::map<std::pair<int, int>, Vec> sums;
  std::vector<std::pair<int, int>> smooth;
  int group = 0;

  Ref corner(std::string_view word) {
    auto slash = word.find('/');
    Ref r{index(word.substr(0, slash), points.size())};
    if (slash == word.npos)
      return r;
    word.remove_prefix(slash + 1);
    slash = word.find('/');
    if (slash != 0)
      r.uv = index(word.substr(0, slash), coords.size());
    if (slash != word.npos)
      r.normal = index(word.substr(slash + 1), normals.size());
    return r;
  }
  void triangle(Ref a, Ref b, Ref c) {
    auto area =
        cross(points[b.vertex] - points[a.vertex], points[c.vertex] - points[a.vertex]);
    auto normal = normalized(area);
    require(mesh.corners.size() + 3 <= maxCorners, "Limit the OBJ to 100000 triangles");
    for (auto r : {a, b, c}) {
      Corner v{points[r.vertex], r.normal >= 0 ? normals[r.normal] : normal};
      if (r.uv >= 0) {
        auto uv = coords[r.uv];
        v.u = uv.x;
        v.v = uv.y;
        v.uv = mesh.uv = true;
      }
      auto key = std::make_pair(r.normal < 0 ? group : 0, r.vertex);
      if (key.first)
        sums[key] = sums[key] + area;
      smooth.push_back(key);
      mesh.corners.push_back(v);
    }
  }
  // Ear clipping in the dominant projection preserves concave face outlines.
  void face(std::istream &in) {
    std::vector<Ref> poly;
    std::string word;
    while (in >> word) {
      require(poly.size() < 128, "Limit OBJ faces to 128 corners");
      poly.push_back(corner(word));
    }
    require(poly.size() >= 3, "A face needs at least three corners");
    Vec normal{};
    for (size_t i = 0; i < poly.size(); i++)
      normal = normal + cross(points[poly[i].vertex],
                              points[poly[(i + 1) % poly.size()].vertex]);
    auto orient = [&](Ref a, Ref b, Ref c) {
      auto v = cross(points[b.vertex] - points[a.vertex],
                     points[c.vertex] - points[a.vertex]);
      return v.x * normal.x + v.y * normal.y + v.z * normal.z;
    };
    while (poly.size() > 3) {
      bool clipped = false;
      for (size_t i = 0; i < poly.size(); ++i) {
        auto a = poly[(i + poly.size() - 1) % poly.size()], b = poly[i],
             c = poly[(i + 1) % poly.size()];
        if (orient(a, b, c) <= 0)
          continue;
        bool contains = false;
        for (auto p : poly) {
          if (p.vertex == a.vertex || p.vertex == b.vertex || p.vertex == c.vertex)
            continue;
          if (orient(a, b, p) >= 0 && orient(b, c, p) >= 0 && orient(c, a, p) >= 0) {
            contains = true;
            break;
          }
        }
        if (contains)
          continue;
        triangle(a, b, c);
        poly.erase(poly.begin() + i);
        clipped = true;
        break;
      }
      require(clipped, "Cannot triangulate this face. Check the winding and "
                       "duplicate points.");
    }
    triangle(poly[0], poly[1], poly[2]);
  }
  void finish() {
    require(!mesh.corners.empty(), "No faces in this OBJ");
    Vec lo = mesh.corners[0].p, hi = lo;
    for (size_t i = 0; i < mesh.corners.size(); i++) {
      auto &v = mesh.corners[i];
      if (smooth[i].first)
        v.n = normalized(sums.at(smooth[i]));
      lo = {std::min(lo.x, v.p.x), std::min(lo.y, v.p.y), std::min(lo.z, v.p.z)};
      hi = {std::max(hi.x, v.p.x), std::max(hi.y, v.p.y), std::max(hi.z, v.p.z)};
    }
    mesh.center = (lo + hi) * .5;
    Vec size = hi - lo;
    mesh.extent = std::max(.0001, std::hypot(size.x, size.y, size.z));
  }
};
} // namespace

Mesh readObj(const std::filesystem::path &file, Edit &edit) {
  extension(file);
  require(std::filesystem::is_regular_file(file) &&
              std::filesystem::file_size(file) <= maxFile,
          "Select an OBJ up to 64 MiB");
  std::ifstream input(file, std::ios::binary);
  require(bool(input), "Cannot open OBJ");
  Reader r;
  Edit loaded;
  size_t bytes = 0;
  std::string line;
  while (std::getline(input, line)) {
    bytes += line.size() + 1;
    require(bytes <= maxFile + 1 && line.size() <= 16384 &&
                line.find('\0') == line.npos,
            "Invalid OBJ text");
    if (line.rfind("# OpenBHD material ", 0) == 0) {
      std::istringstream in(line.substr(19));
      in.imbue(std::locale::classic());
      for (auto &v : loaded.material) {
        v = read(in);
        require(v >= 0 && v <= 1, "Material value outside 0 to 1");
      }
      continue;
    }
    if (line.rfind("# OpenBHD clip ", 0) == 0) {
      std::istringstream in(line.substr(15));
      require(loaded.keys.empty() && bool(in >> loaded.end >> loaded.fps) &&
                  loaded.end >= 1 && loaded.end <= 3600 && loaded.fps >= 1 &&
                  loaded.fps <= 60 && (in >> std::ws).eof(),
              "Invalid animation timing");
      continue;
    }
    if (line.rfind("# OpenBHD key ", 0) == 0) {
      std::istringstream in(line.substr(14));
      in.imbue(std::locale::classic());
      int frame;
      require(bool(in >> frame) && frame >= 0 && frame <= loaded.end &&
                  loaded.keys.size() < 2048,
              "Invalid keyframe");
      Pose pose = neutral;
      for (int i = 0; i < 5; ++i)
        pose[i] = read(in);
      if (!(in >> std::ws).eof()) {
        pose[5] = read(in);
        pose[6] = read(in);
        int ease;
        require(bool(in >> ease) && ease >= 0 && ease <= 2 && (in >> std::ws).eof(),
                "Invalid animation curve");
        if (ease)
          loaded.easing[frame] = ease;
      }
      require(pose[4] >= .05 && pose[4] <= 20 &&
                  loaded.keys.emplace(frame, pose).second,
              "Invalid or duplicate keyframe");
      continue;
    }
    if (auto comment = line.find('#'); comment != line.npos)
      line.resize(comment);
    std::istringstream in(line);
    in.imbue(std::locale::classic());
    std::string cmd;
    if (!(in >> cmd))
      continue;
    if (cmd == "v" || cmd == "vn" || cmd == "vt") {
      auto &values = cmd == "v" ? r.points : cmd == "vn" ? r.normals : r.coords;
      require(values.size() < maxCorners, "Too many OBJ attributes");
      Vec v{read(in), read(in), cmd == "vt" ? 0 : read(in)};
      values.push_back(cmd == "vn" ? normalized(v) : v);
    } else if (cmd == "s") {
      std::string group;
      require(bool(in >> group));
      if (group == "off" || group == "0")
        r.group = 0;
      else if (group == "on")
        r.group = 1;
      else {
        auto end = group.data() + group.size();
        auto result = std::from_chars(group.data(), end, r.group);
        require(result.ec == std::errc{} && result.ptr == end && r.group > 0,
                "Invalid smoothing group");
      }
    } else if (cmd == "f")
      r.face(in);
    // Never follow mtllib, call or filesystem references from a model.
  }
  require(input.eof(), "Cannot read OBJ");
  r.finish();
  edit = std::move(loaded);
  return std::move(r.mesh);
}

Transform::Transform(const Edit &e, Vec origin, const Pose &p)
    : edit(e), center(origin), pose(p) {
  double angle = pose[3] * .017453292519943295;
  c = std::cos(angle);
  s = std::sin(angle);
  constexpr double rad = .017453292519943295;
  cx = std::cos(pose[5] * rad);
  sx = std::sin(pose[5] * rad);
  cy = std::cos(pose[6] * rad);
  sy = std::sin(pose[6] * rad);
}
Vec Transform::rotate(Vec v) const {
  if (edit.swapYZ)
    v = {v.x, -v.z, v.y};
  if (edit.mirror)
    v.x = -v.x;
  v = {v.x, v.y * cx - v.z * sx, v.y * sx + v.z * cx};
  v = {v.x * cy + v.z * sy, v.y, -v.x * sy + v.z * cy};
  return {v.x * c - v.y * s, v.x * s + v.y * c, v.z};
}
Vec Transform::point(Vec v) const {
  return (edit.center ? Vec{} : center) + rotate(v - center) * (edit.scale * pose[4]) +
         Vec{pose[0], pose[1], pose[2]};
}
Vec Transform::normal(Vec n) const { return rotate(n) * (edit.flip ? -1 : 1); }
Pose sample(const Edit &e, int frame) {
  if (e.keys.empty())
    return neutral;
  auto hi = e.keys.lower_bound(frame);
  if (hi == e.keys.end())
    return e.keys.rbegin()->second;
  if (hi == e.keys.begin() || hi->first == frame)
    return hi->second;
  auto lo = std::prev(hi);
  double t = double(frame - lo->first) / (hi->first - lo->first);
  int curve = e.curve(frame);
  if (curve == 2)
    return lo->second;
  if (curve == 1)
    t = t * t * (3 - 2 * t);
  Pose p;
  for (size_t i = 0; i < p.size(); ++i)
    p[i] = (1 - t) * lo->second[i] + t * hi->second[i];
  return p;
}

void writeObj(const std::filesystem::path &file, const Mesh &mesh, const Edit &edit) {
  extension(file);
  require(!mesh.corners.empty(), "Import an OBJ before export");
  std::ostringstream out;
  out.imbue(std::locale::classic());
  out << std::setprecision(10) << "# OpenBHD mesh. Z up.\n# OpenBHD clip " << edit.end
      << ' ' << edit.fps << '\n';
  out << "# OpenBHD material";
  for (double channel : edit.material)
    out << ' ' << channel;
  out << '\n';
  for (auto &[frame, p] : edit.keys) {
    out << "# OpenBHD key " << frame;
    for (auto n : p)
      out << ' ' << n;
    out << ' ' << edit.curve(frame);
    out << '\n';
  }
  Transform tr(edit, mesh.center, neutral);
  size_t uv = 0;
  for (size_t i = 0; i < mesh.corners.size(); i += 3) {
    std::array<size_t, 3> tex{};
    for (int k = 0; k < 3; k++) {
      auto &v = mesh.corners[i + k];
      auto p = tr.point(v.p), n = tr.normal(v.n);
      require(std::max({std::abs(p.x), std::abs(p.y), std::abs(p.z)}) <= 100000,
              "Scale exceeds OBJ bounds");
      out << "v " << p.x << " " << p.y << " " << p.z << "\n";
      if (v.uv) {
        out << "vt " << v.u << " " << v.v << "\n";
        tex[k] = ++uv;
      }
      out << "vn " << n.x << " " << n.y << " " << n.z << "\n";
    }
    out << "f";
    for (int k :
         {0, edit.mirror != edit.flip ? 2 : 1, edit.mirror != edit.flip ? 1 : 2}) {
      out << " " << i + k + 1 << "/";
      if (tex[k])
        out << tex[k];
      out << "/" << i + k + 1;
    }
    out << "\n";
    require(out.tellp() <= std::streamoff(maxFile), "Export exceeds 64 MiB");
  }
  require(out.good(), "Could not encode OBJ");
  writeAtomic(file, out.str());
}
} // namespace model
