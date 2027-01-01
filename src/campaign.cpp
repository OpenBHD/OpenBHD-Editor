#include "campaign.hpp"
#include "document.hpp"
#include "view.hpp"
#include <stdexcept>
#ifdef OPENBHD_ENGINE
#include "../tools/preview.cpp"
#include <sstream>

bool importCampaign(const std::filesystem::path &game, const std::string &code,
                    editor::Document &doc, ::View &view) {
  if (code.size() != 4 ||
      (code.substr(0, 2) != "BH" && code.substr(0, 2) != "TS") ||
      code.find_first_not_of("0123456789", 2) != std::string::npos)
    throw std::runtime_error("Invalid campaign code");
  std::stringstream stream(std::ios::in | std::ios::out | std::ios::binary);
  stream.exceptions(std::ios::badbit | std::ios::failbit);
  auto tiles = std::make_shared<bhd::GroundTiles>();
  bhd::Terrain detail;
  exportScene(stream, game, code, {}, tiles.get(), &detail);
  const bool ts = code.substr(0, 2) == "TS";
  const auto archive = game / (ts ? "EXP1.PFF" : "localres.pff");
  const auto name = (ts ? "tsbhd_" : "spbhd_") + code.substr(2) + ".bms";
  editor::Document loaded;
  loaded.loadBytes(bhd::member(archive, name));
  view.loadStream(stream);
  view.setDetail(detail.detail, detail.detailSize, detail.detailMean,
                 detail.detailRepeat);
  view.groundMaterial = [tiles](int x, int y, uint32_t base) {
    return tiles->color(x, y, base);
  };
  doc = std::move(loaded);
  return true;
}
#else
bool importCampaign(const std::filesystem::path &, const std::string &,
                    editor::Document &, View &) {
  throw std::runtime_error(
      "Campaign import requires an editor built with OPENBHD_ENGINE");
}
#endif
std::string campaignScript(const std::filesystem::path &game,
                           const std::string &code) {
#ifdef OPENBHD_ENGINE
  bool ts = code.substr(0, 2) == "TS";
  auto bytes =
      bhd::member(game / (ts ? "EXP1.PFF" : "localres.pff"),
                  (ts ? "tsbhd_" : "spbhd_") + code.substr(2) + ".wac");
  return {bytes.begin(), bytes.end()};
#else
  (void)game;
  (void)code;
  return {};
#endif
}
