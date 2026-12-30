#include "file_io.hpp"

#include <fstream>
#include <sstream>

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
