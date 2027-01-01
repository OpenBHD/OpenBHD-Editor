#pragma once
#include <filesystem>
#include <string>
namespace editor {
class Document;
}
class View;
bool importCampaign(const std::filesystem::path &game, const std::string &code,
                    editor::Document &doc, View &view);
std::string campaignScript(const std::filesystem::path &game, const std::string &code);

// Resolve a loose mission against installed campaign terrain. An empty
// result leaves the caller's asset library and scene unchanged.
std::string importLooseScene(const std::filesystem::path &game, const editor::Document &doc,
                             editor::Document &templates, View &scene);
