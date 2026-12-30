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

TEST_CASE(openOrCreateFileLoadsExistingContent)
{
    std::filesystem::path path =
        std::filesystem::temp_directory_path() / "looseletters-existing-test.txt";
    std::error_code ignored;
    std::filesystem::remove(path, ignored);

    std::string error;
    REQUIRE(saveFile(path.string(), "saved text", error));

    std::string contents = "stale";
    REQUIRE(openOrCreateFile(path.string(), contents, error));
    CHECK_EQ(contents, std::string("saved text"));
    std::filesystem::remove(path, ignored);
}

TEST_CASE(saveFileOverwritesOldContent)
{
    std::filesystem::path path =
        std::filesystem::temp_directory_path() / "looseletters-overwrite-test.txt";
    std::error_code ignored;
    std::filesystem::remove(path, ignored);

    std::string error;
    REQUIRE(saveFile(path.string(), "first", error));
    REQUIRE(saveFile(path.string(), "second", error));

    std::string contents;
    REQUIRE(openOrCreateFile(path.string(), contents, error));
    CHECK_EQ(contents, std::string("second"));
    std::filesystem::remove(path, ignored);
}

TEST_CASE(saveFileReportsMissingFolder)
{
    std::filesystem::path path =
        std::filesystem::temp_directory_path() / "looseletters-missing-save-dir" / "out.txt";
    std::string error;
    CHECK(!saveFile(path.string(), "text", error));
    CHECK(!error.empty());
}
