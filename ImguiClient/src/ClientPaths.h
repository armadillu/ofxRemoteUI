#pragma once

#include <filesystem>
#include <string>

namespace ClientPaths {
std::filesystem::path dataDirectory();
std::string settingsFile(const std::string &name);
std::string existingSettingsFile(const std::string &name);
std::string fileDialog(const char *title, const char *saveName = nullptr);
bool isBindingsFile(const std::string &path);
void openProjectPage();
}
