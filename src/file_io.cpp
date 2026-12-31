#include "file_io.hpp"

#include <algorithm>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <sstream>

namespace
{
// where the recent files list lives, in the normal linux config place
std::filesystem::path recentPath()
{
    const char* config = std::getenv("XDG_CONFIG_HOME");
    if (config && *config) return std::filesystem::path(config) / "looseletters" / "recent";
    const char* home = std::getenv("HOME");
    if (home && *home) return std::filesystem::path(home) / ".config" / "looseletters" / "recent";
    return std::filesystem::temp_directory_path() / "looseletters-recent";
}
}

bool openOrCreateFile(const std::string& path, std::string& contents, std::string& error)
{
    std::ifstream input(path, std::ios::binary);
    if (input)
    {
        std::ostringstream buffer;
        buffer << input.rdbuf();
        if (input.bad())
        {
            error = "Could not read file: " + path;
            return false;
        }
        contents = buffer.str();
        return true;
    }

    // file is missing, create an empty one so ctrl+s has somewhere to go
    std::ofstream output(path, std::ios::binary);
    if (!output)
    {
        error = "Could not open or create file: " + path;
        return false;
    }
    contents.clear();
    return true;
}

bool saveFile(const std::string& path, const std::string& contents, std::string& error)
{
    std::ofstream output(path, std::ios::binary | std::ios::trunc);
    if (!output)
    {
        error = "Could not save file: " + path;
        return false;
    }
    output.write(contents.data(), (std::streamsize)contents.size());
    if (!output)
    {
        error = "Could not save file: " + path;
        return false;
    }
    return true;
}

std::vector<FileEntry> listFolder(const std::string& directory, std::string& error)
{
    namespace fs = std::filesystem;

    std::vector<FileEntry> entries;
    fs::path path = directory.empty() ? fs::current_path() : fs::path(directory);
    std::error_code ec;
    fs::directory_iterator it(path, ec);
    if (ec)
    {
        error = "Could not open folder: " + path.string();
        return entries;
    }

    for (const auto& entry : it)
    {
        bool isDir = entry.is_directory(ec);
        if (ec)
        {
            ec.clear();
            continue;
        }
        entries.push_back({entry.path().filename().string(), entry.path().string(), isDir});
    }

    // folders first, then files by name
    std::sort(entries.begin(), entries.end(), [](const FileEntry& a, const FileEntry& b)
    {
        if (a.directory != b.directory) return a.directory > b.directory;
        return a.name < b.name;
    });
    return entries;
}

std::vector<std::string> loadRecentFiles()
{
    std::vector<std::string> paths;
    std::ifstream input(recentPath());
    std::string line;
    while (std::getline(input, line))
    {
        if (line.empty()) continue;
        std::error_code ec;
        if (std::filesystem::is_regular_file(line, ec))
            paths.push_back(line);
    }
    return paths;
}

bool addRecentFile(const std::string& path, std::string& error)
{
    std::error_code ec;
    std::string full = std::filesystem::absolute(path, ec).lexically_normal().string();
    if (ec) full = path;

    std::vector<std::string> paths = loadRecentFiles();
    paths.erase(std::remove(paths.begin(), paths.end(), full), paths.end());
    paths.insert(paths.begin(), full);
    if (paths.size() > 10) paths.resize(10);

    std::filesystem::path file = recentPath();
    std::filesystem::create_directories(file.parent_path(), ec);
    std::ofstream output(file, std::ios::trunc);
    if (!output)
    {
        error = "Could not save recent files";
        return false;
    }
    for (const std::string& recent : paths) output << recent << '\n';
    if (!output)
    {
        error = "Could not save recent files";
        return false;
    }
    return true;
}
