#include "test_framework.hpp"
#include "file_io.hpp"

#include <filesystem>

TEST_CASE(openOrCreateFileCreatesAndLoads)
{
    std::filesystem::path path =
        std::filesystem::temp_directory_path() / "looseletters-file-io-test.txt";
    std::error_code ignored;
    std::filesystem::remove(path, ignored);

    std::string contents = "old";
    std::string error;
    REQUIRE(openOrCreateFile(path.string(), contents, error));
    CHECK(contents.empty());

    contents = "print('hello')\n";
    REQUIRE(saveFile(path.string(), contents, error));
    contents.clear();
    REQUIRE(openOrCreateFile(path.string(), contents, error));
    CHECK_EQ(contents, "print('hello')\n");
    std::filesystem::remove(path, ignored);
}

TEST_CASE(openOrCreateFileReportsMissingParent)
{
    std::filesystem::path path =
        std::filesystem::temp_directory_path() / "looseletters-missing-parent" / "new.py";
    std::string contents;
    std::string error;
    CHECK(!openOrCreateFile(path.string(), contents, error));
    CHECK(!error.empty());
}
