#include "compound.hpp"
#include "atomic.hpp"
#include <algorithm>
#include <cmath>
#include <fstream>
#include <string_view>

namespace editor {
namespace {
namespace fs = std::filesystem;
using Bytes = std::vector<unsigned char>;
constexpr size_t stride = 176, limit = 256;
constexpr double rad = .017453292519943295;
void require(bool value, const char *message = "Invalid compound library") {
  if (!value)
    throw std::runtime_error(message);
}
void nameCheck(const std::string &name) {
  require(name.size() >= 1 && name.size() <= 48 &&
              name.find_first_not_of("ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmno"
                                     "pqrstuvwxyz0123456789_-") ==
                  std::string::npos,
          "Use 1 to 48 letters, digits, hyphens or underscores");
}
uint16_t word(const Bytes &b, size_t p) {
  return b[p] | (unsigned(b[p + 1]) << 8);
}
double coord(const Bytes &b, size_t p) {
  return int32_t(word(b, p) | (uint32_t(word(b, p + 2)) << 16)) / 65536.;
}
void put(Bytes &row, size_t p, double value) {
  double fixed = std::round(value * 65536.);
  require(fixed >= INT32_MIN && fixed <= INT32_MAX,
          "Position outside mission bounds");
  for (int i = 0; i < 4; ++i)
    row[p + i] =
        static_cast<unsigned char>(uint32_t(int32_t(fixed)) >> (8 * i));
}
void set(Bytes &row, Placement p, bool turn = true) {
  put(row, 16, p.x);
  put(row, 20, p.y);
  put(row, 24, p.z);
  if (turn) {
    require(std::isfinite(p.heading), "Invalid heading");
    int heading = int(std::round(std::fmod(p.heading, 360.)) + 360) % 360;
    row[52] = static_cast<unsigned char>(heading);
    row[53] = static_cast<unsigned char>(heading >> 8);
  }
}
void checkPosition(Placement p) {
  for (auto v : {p.x, p.y, p.z})
    require(v >= -32768 && v <= 32768, "Position outside mission bounds");
}

// Legacy .compounds files are JSON dictionaries of names and base64 GROUP1
// records. Both the six-byte header and every 177-byte entry use whole triples.
constexpr std::string_view alphabet =
    "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";
std::string encode(const Bytes &bytes) {
  std::string result;
  result.reserve(bytes.size() / 3 * 4);
  for (size_t i = 0; i < bytes.size(); i += 3) {
    unsigned v = (bytes[i] << 16) | (bytes[i + 1] << 8) | bytes[i + 2];
    for (int k : {18, 12, 6, 0})
      result += alphabet[(v >> k) & 63];
  }
  return result;
}
Bytes decode(const std::string &text) {
  require(text.size() % 4 == 0 && text.size() <= (6 + 177 * limit) / 3 * 4);
  Bytes bytes;
  bytes.reserve(text.size() / 4 * 3);
  for (size_t i = 0; i < text.size(); i += 4) {
    unsigned v = 0;
    for (int j = 0; j < 4; ++j) {
      auto digit = alphabet.find(text[i + j]);
      require(digit != alphabet.npos);
      v = v * 64 + unsigned(digit);
    }
    for (int k : {16, 8, 0})
      bytes.push_back(static_cast<unsigned char>(v >> k));
  }
  require(bytes.size() >= 183 && (bytes.size() - 6) % 177 == 0 &&
          std::equal(bytes.begin(), bytes.begin() + 6, "GROUP1"));
  return bytes;
}
std::string quoted(std::istream &in, size_t max) {
  require((in >> std::ws).get() == '"');
  std::string value;
  for (int ch = in.get(); ch != '"'; ch = in.get()) {
    require(ch != EOF && value.size() < max);
    value += char(ch);
  }
  return value;
}
fs::path sidecar(fs::path mission) {
  require(!mission.empty(), "Save the mission first");
  return mission.replace_extension(".compounds");
}
} // namespace
void Compounds::checkGroup(const Document::Group &group) {
  require(!group.empty() && group.size() <= limit, "Select 1 to 256 objects");
  for (auto &item : group) {
    require(item.row.size() == stride && item.partition >= 0 &&
            item.partition <= 3);
    auto type = word(item.row, 0);
    require(item.partition != 2 && type != 6001 && type != 6005 && type != 6088,
            "Deselect markers before copying scenery");
  }
}
void Compounds::store(const std::string &name, const Document &doc,
                      const Selection &indices) {
  nameCheck(name);
  require(!groups.count(name), "Choose a new compound name");
  require(groups.size() < 32, "The mission already has 32 compounds");
  auto group = doc.collect(indices);
  checkGroup(group);
  groups.emplace(name, std::move(group));
  modified = true;
}
void Compounds::remove(const std::string &name) {
  require(groups.erase(name) != 0, "Unknown compound");
  modified = true;
}
std::vector<std::string> Compounds::names() const {
  std::vector<std::string> keys;
  for (auto &entry : groups)
    keys.push_back(entry.first);
  return keys;
}
void Compounds::position(Document::Group &group, Placement p, double angle,
                         double scale, bool anchor) {
  checkPosition(p);
  require(angle >= -3600 && angle <= 3600,
          "Turn must be between -3600 and 3600 degrees");
  require(scale >= .01 && scale <= 100, "Scale must be between 0.01 and 100");
  double cx = 0, cy = 0, minZ = 32768;
  for (auto &item : group) {
    cx += coord(item.row, 16);
    cy += coord(item.row, 20);
    minZ = std::min(minZ, coord(item.row, 24));
  }
  cx /= group.size();
  cy /= group.size();
  if (anchor)
    p.z -= minZ;
  else {
    p.x += cx;
    p.y += cy;
  }
  double c = std::cos(angle * rad) * scale, s = std::sin(angle * rad) * scale;
  for (auto &item : group) {
    auto &row = item.row;
    double x = coord(row, 16) - cx, y = coord(row, 20) - cy;
    set(row,
        {p.x + c * x + s * y, p.y - s * x + c * y, p.z + coord(row, 24),
         int16_t(word(row, 52)) + angle},
        angle != 0);
  }
}
Selection Compounds::stamp(Document &doc, const std::string &name, Placement p,
                           double angle, double scale) const {
  auto it = groups.find(name);
  require(it != groups.end(), "Unknown compound");
  auto group = it->second;
  position(group, p, angle, scale, true);
  return doc.insert(group, 0, 0, 0);
}
Selection Compounds::transform(Document &doc, const Selection &indices,
                               Placement p, double angle, double scale,
                               bool duplicate) {
  doc.validate(indices);
  Document::Group group;
  for (auto i : indices) {
    auto it = doc.bytes().begin() + doc.state.first + i * stride;
    group.push_back({doc.objects()[i].partition, Bytes(it, it + stride)});
  }
  if (duplicate)
    checkGroup(group);
  position(group, p, angle, scale, false);
  if (duplicate)
    return doc.insert(group, 0, 0, 0);
  auto next = doc.bytes();
  for (size_t i = 0; i < indices.size(); ++i)
    std::copy(group[i].row.begin(), group[i].row.end(),
              next.begin() + doc.state.first + indices[i] * stride);
  doc.commit(std::move(next));
  return indices;
}
Path Compounds::sample(const Path &points, double spacing, double angle) {
  require(points.size() >= 2 && points.size() <= 128,
          "Draw a line with 2 to 128 points");
  require(spacing >= .1 && spacing <= 1000,
          "Spacing must be between 0.1 and 1000 metres");
  require(angle >= -3600 && angle <= 3600, "Invalid angle offset");
  for (auto p : points)
    checkPosition(p);
  Path result;
  double distance = 0;
  for (size_t i = 1; i < points.size(); ++i) {
    auto a = points[i - 1], b = points[i];
    double dx = b.x - a.x, dy = b.y - a.y, length = std::hypot(dx, dy);
    require(length >= .001, "Consecutive points must be distinct");
    double bearing = std::atan2(dx, dy) / rad + angle;
    while (result.size() * spacing < distance + length - 1e-7) {
      require(result.size() < limit,
              "Shorten the line or increase spacing. Limit is 256 objects.");
      double t =
          std::clamp((result.size() * spacing - distance) / length, 0., 1.);
      result.push_back(
          {a.x + t * dx, a.y + t * dy, a.z + t * (b.z - a.z), bearing});
    }
    distance += length;
  }
  return result;
}
Selection Compounds::placeLine(Document &doc, size_t index, const Path &samples,
                               const Document *library) {
  require(!samples.empty() && samples.size() <= limit,
          "Place 1 to 256 objects");
  auto original = (library ? *library : doc).collect({index});
  checkGroup(original);
  require(original.front().partition == 1,
          "Select a static road or fence piece");
  Document::Group pieces(samples.size(), original.front());
  for (size_t i = 0; i < samples.size(); ++i)
    set(pieces[i].row, samples[i]);
  return doc.insert(pieces, 0, 0, 0);
}
void Compounds::load(const fs::path &mission) {
  auto path = sidecar(mission);
  Compounds next;
  if (fs::exists(path)) {
    require(fs::is_regular_file(fs::symlink_status(path)) &&
            fs::file_size(path) <= 2 * 1024 * 1024);
    std::ifstream input(path, std::ios::binary);
    require((input >> std::ws).get() == '{');
    if ((input >> std::ws).peek() != '}')
      for (;;) {
        auto name = quoted(input, 48);
        nameCheck(name);
        require(next.groups.size() < 32 && !next.groups.count(name));
        require((input >> std::ws).get() == ':');
        auto bytes = decode(quoted(input, (6 + 177 * limit) / 3 * 4));
        auto &group = next.groups[name];
        for (size_t i = 6; i < bytes.size(); i += 177) {
          auto start = bytes.begin() + i + 1;
          group.push_back({bytes[i], Bytes(start, start + stride)});
        }
        checkGroup(group);
        if ((input >> std::ws).peek() != ',')
          break;
        input.get();
      }
    require((input >> std::ws).get() == '}' &&
            (input >> std::ws).peek() == EOF && input.eof());
    next.source = path;
  }
  *this = std::move(next);
}
void Compounds::save(const fs::path &mission, SaveBatch *batch) {
  auto path = sidecar(mission);
  if (path == source && !modified)
    return;
  require(path == source || !fs::exists(path),
          "Compound library already exists. Choose another mission name.");
  if (!groups.empty() || path == source) {
    std::string output = "{";
    for (auto &entry : groups) {
      Bytes b{'G', 'R', 'O', 'U', 'P', '1'};
      for (auto &item : entry.second) {
        b.push_back(static_cast<unsigned char>(item.partition));
        b.insert(b.end(), item.row.begin(), item.row.end());
      }
      if (output.size() > 1)
        output += ',';
      output += "\"" + entry.first + "\":\"" + encode(b) + "\"";
    }
    writeAtomic(path, output + "}\n", batch);
  } else
    path.clear();
  onSaved(batch, [this, path]() mutable {
    source.swap(path);
    modified = false;
  });
}
} // namespace editor
