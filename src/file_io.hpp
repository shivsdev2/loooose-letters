#pragma once

#include <string>

bool openOrCreateFile(const std::string& path, std::string& contents, std::string& error);
bool saveFile(const std::string& path, const std::string& contents, std::string& error);
