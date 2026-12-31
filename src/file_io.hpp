#pragma once

#include <string>
#include <vector>

struct FileEntry
{
    std::string name;
    std::string path;
    bool directory = false;
};

bool openOrCreateFile(const std::string& path, std::string& contents, std::string& error);
bool saveFile(const std::string& path, const std::string& contents, std::string& error);
std::vector<FileEntry> listFolder(const std::string& directory, std::string& error);
std::vector<std::string> loadRecentFiles();
bool addRecentFile(const std::string& path, std::string& error);
