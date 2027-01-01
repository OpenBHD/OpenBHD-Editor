#pragma once
#include <filesystem>
#include <string>
int runMcp(const std::filesystem::path &game, const std::string &code,
           const std::filesystem::path &workspace = {}, bool live = false);
