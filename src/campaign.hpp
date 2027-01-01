#pragma once
#include <filesystem>
#include <string>
namespace editor {
class Document;
}
class View;
bool importCampaign(const std::filesystem::path &game, const std::string &code,
                    editor::Document &doc, View &view);
std::string campaignScript(const std::filesystem::path &game,const std::string &code);
