#include "test_framework.hpp"
#include "utils.hpp"

#include <filesystem>

TEST_CASE(findTextCase)
{
    CHECK_EQ(findText("Hello hello HELLO", "hello"),
             (std::vector<int>{ 0, 6, 12 }));
    CHECK_EQ(findText("abc", "ABC"), (std::vector<int>{ 0 }));
}

TEST_CASE(findTextOverlap)
{
    CHECK_EQ(findText("aaaa", "aa"), (std::vector<int>{ 0, 1, 2 }));
    CHECK_EQ(findText("AAAA", "aa"), (std::vector<int>{ 0, 1, 2 }));
}

TEST_CASE(findTextEmpty)
{
    CHECK(findText("some text", "").empty());
    CHECK(findText("some text", "missing").empty());
    CHECK(findText("short", "a longer search").empty());
    CHECK(findText("", "text").empty());
}

TEST_CASE(containsCase)
{
    CHECK(containsText("Loose Letters", "letters"));
    CHECK(containsText("LOOSE", "loose"));
    CHECK(!containsText("Loose Letters", ""));
    CHECK(!containsText("Loose Letters", "missing"));
}

TEST_CASE(countWordsBasic)
{
    Editor editor;
    std::vector<Word> words;

    CHECK_EQ(countWords(editor, words), 0);

    editor.text = "hello world";
    CHECK_EQ(countWords(editor, words), 2);

    editor.text = "  hello\tworld\nagain  ";
    CHECK_EQ(countWords(editor, words), 3);

    editor.text = "one";
    Word droppedWord{};
    droppedWord.text = "extra";
    words.push_back(droppedWord);
    CHECK_EQ(countWords(editor, words), 2);
}

TEST_CASE(countWordsCache)
{
    Editor editor;
    std::vector<Word> words;
    editor.text = "one two";

    CHECK_EQ(countWords(editor, words), 2);
    CHECK(editor.countCacheValid);

    editor.text = "one two three";
    CHECK_EQ(countWords(editor, words), 3);

    Word droppedWord{};
    droppedWord.text = "extra";
    words.push_back(droppedWord);
    CHECK_EQ(countWords(editor, words), 4);
}

TEST_CASE(exeDir)
{
    const std::string directory = getExeDir();
    CHECK(!directory.empty());
    CHECK(std::filesystem::exists(directory));
    CHECK(std::filesystem::is_directory(directory));
}
