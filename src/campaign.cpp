#include "campaign.hpp"
#include "document.hpp"
#include "view.hpp"
#include <stdexcept>
#ifdef OPENBHD_ENGINE
#include "../tools/preview.cpp"
#include <sstream>
#include <tuple>

namespace {
bhd::Bytes campaignBytes(const std::filesystem::path &game, const std::string &code) {
  const bool ts = code.substr(0, 2) == "TS";
  return bhd::member(game / (ts ? "EXP1.PFF" : "localres.pff"),
                     (ts ? "tsbhd_" : "spbhd_") + code.substr(2) + ".bms");
}

std::string fieldKey(const bhd::Bytes &bytes, size_t pos, size_t length) {
  std::string key;
  for (size_t i = pos; i < pos + length && bytes[i]; ++i) {
    char c = char(bytes[i]);
    key += c >= 'A' && c <= 'Z' ? char(c + 'a' - 'A') : c;
  }
  return key;
}

std::string terrainKey(const bhd::Bytes &bytes) {
  auto key = fieldKey(bytes, 68, 16);
  if (key.size() >= 4 && key.compare(key.size() - 4, 4, ".trn") == 0)
    key.resize(key.size() - 4);
  return key;
}

void buildScene(const std::filesystem::path &game, const std::string &code,
                const std::set<int> &extras, ::View &view, const int *water = nullptr) {

  std::stringstream stream(std::ios::in | std::ios::out | std::ios::binary);
  stream.exceptions(std::ios::badbit | std::ios::failbit);
  auto tiles = std::make_shared<bhd::GroundTiles>();
  bhd::Terrain detail;
  exportScene(stream, game, code, extras, tiles.get(), &detail, water);
  view.loadStream(stream);
  view.setDetail(detail.detail, detail.detailSize, detail.detailMean, detail.detailRepeat);
  view.groundMaterial = [tiles](int x, int y, uint32_t base) {
    return tiles->color(x, y, base);
  };
}
} // namespace

std::string importLooseScene(const std::filesystem::path &game, const editor::Document &doc,
                             editor::Document &templates, ::View &scene) {
  const auto &bytes = doc.bytes();
  if (game.empty() || bytes.empty())
    return {};
  const auto terrain = terrainKey(bytes);
  if (terrain.empty())
    return {};
  std::set<int> types;
  for (const auto &object : doc.objects())
    types.insert(object.type);
  std::string code;
  editor::Document best;
  std::tuple<bool, bool, bool, size_t> score{};
  // Shared terrain can have different tile overlays. Never substitute the
  // installed mission's object placements or route data for the loose file.
  const auto atlas = fieldKey(bytes, 280, 16);
  for (const auto &candidate : bhd::catalog(game)) {
    auto raw = campaignBytes(game, candidate);
    if (raw.size() < 616 || terrainKey(raw) != terrain)
      continue;
    editor::Document original;
    original.loadBytes(std::move(raw));
    std::set<int> common;
    for (const auto &object : original.objects())
      if (types.count(object.type))
        common.insert(object.type);
    auto rank = std::make_tuple(original.bytes() == bytes, original.title() == doc.title(),
                                fieldKey(original.bytes(), 280, 16) == atlas, common.size());
    if (code.empty() || rank > score) {
      code = candidate;
      best = std::move(original);
      score = rank;
      if (std::get<0>(rank))
        break;
    }
  }
  if (code.empty())
    return {};
  for (const auto &object : best.objects())
    types.erase(object.type);
  int water = int32_t(uint32_t(bytes[152]) | uint32_t(bytes[153]) << 8 |
                      uint32_t(bytes[154]) << 16 | uint32_t(bytes[155]) << 24);
  ::View loaded;
  buildScene(game, code, types, loaded, &water);
  scene = std::move(loaded);
  templates = std::move(best);
  return code;
}

bool importCampaign(const std::filesystem::path &game, const std::string &code,
                    editor::Document &doc, ::View &view) {
  if (code.size() != 4 || (code.substr(0, 2) != "BH" && code.substr(0, 2) != "TS") ||
      code.find_first_not_of("0123456789", 2) != std::string::npos)
    throw std::runtime_error("Invalid campaign code");
  editor::Document loaded;
  loaded.loadBytes(campaignBytes(game, code));
  buildScene(game, code, {}, view);
  doc = std::move(loaded);
  return true;
}
#else
std::string importLooseScene(const std::filesystem::path &, const editor::Document &,
                             editor::Document &, View &) {
  return {};
}
bool importCampaign(const std::filesystem::path &, const std::string &, editor::Document &,
                    View &) {
  throw std::runtime_error("Campaign import requires an editor built with OPENBHD_ENGINE");
}
#endif
std::string campaignScript(const std::filesystem::path &game, const std::string &code) {
#ifdef OPENBHD_ENGINE
  bool ts = code.substr(0, 2) == "TS";
  auto bytes = bhd::member(game / (ts ? "EXP1.PFF" : "localres.pff"),
                           (ts ? "tsbhd_" : "spbhd_") + code.substr(2) + ".wac");
  return {bytes.begin(), bytes.end()};
#else
  (void)game;
  (void)code;
  return {};
#endif
}
