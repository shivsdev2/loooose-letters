#include "test_framework.hpp"
#include "editor.hpp"
#include "raylib.h"

TEST_CASE(splitLinesTest)
{
    CHECK_EQ(splitLines(""), (std::vector<std::string>{ "" }));
    CHECK_EQ(splitLines("abc"), (std::vector<std::string>{ "abc" }));
    CHECK_EQ(splitLines("a\nb"), (std::vector<std::string>{ "a", "b" }));
    CHECK_EQ(splitLines("a\n"), (std::vector<std::string>{ "a", "" }));
    CHECK_EQ(splitLines("\n"), (std::vector<std::string>{ "", "" }));
    CHECK_EQ(splitLines("\n\n"), (std::vector<std::string>{ "", "", "" }));
}

TEST_CASE(lineHelpers)
{
    Editor editor;
    editor.text = "one\ntwo\n\nfour";

    CHECK_EQ(editor.lineStart(-1), 0);
    CHECK_EQ(editor.lineStart(0), 0);
    CHECK_EQ(editor.lineStart(3), 0);
    CHECK_EQ(editor.lineStart(4), 4);
    CHECK_EQ(editor.lineStart(7), 4);
    CHECK_EQ(editor.lineStart(8), 8);
    CHECK_EQ(editor.lineStart(9), 9);
    CHECK_EQ(editor.lineStart(13), 9);

    CHECK_EQ(editor.lineEnd(0), 3);
    CHECK_EQ(editor.lineEnd(3), 3);
    CHECK_EQ(editor.lineEnd(4), 7);
    CHECK_EQ(editor.lineEnd(8), 8);
    CHECK_EQ(editor.lineEnd(9), 13);
    CHECK_EQ(editor.lineEnd(13), 13);

    CHECK_EQ(editor.lineOf(0), 0);
    CHECK_EQ(editor.lineOf(3), 0);
    CHECK_EQ(editor.lineOf(4), 1);
    CHECK_EQ(editor.lineOf(7), 1);
    CHECK_EQ(editor.lineOf(8), 2);
    CHECK_EQ(editor.lineOf(9), 3);
    CHECK_EQ(editor.lineOf(13), 3);
    CHECK_EQ(editor.lineOf(100), 3);
}

TEST_CASE(clampCursor)
{
    Editor editor;
    editor.text = "abc";

    editor.cursor = -5;
    editor.clampCursor();
    CHECK_EQ(editor.cursor, 0);

    editor.cursor = 99;
    editor.clampCursor();
    CHECK_EQ(editor.cursor, 3);

    editor.cursor = 2;
    editor.clampCursor();
    CHECK_EQ(editor.cursor, 2);
}

TEST_CASE(linesCache)
{
    Editor editor;
    editor.text = "one\ntwo";
    CHECK_EQ(editor.lines(), (std::vector<std::string>{ "one", "two" }));

    editor.text = "three";
    CHECK_EQ(editor.lines(), (std::vector<std::string>{ "three" }));
}

TEST_CASE(completionUsesWordsFromDocument)
{
    Editor editor;
    editor.text = "print(value)\nprivate\npri";
    editor.cursor = (int)editor.text.size();
    CHECK_EQ(completionFor(editor), "print");
    CHECK_EQ(completionOptionsFor(editor),
             (std::vector<std::string>{ "print", "private" }));

    editor.text = "print(value)\nprism";
    editor.cursor = (int)editor.text.size();
    CHECK(completionFor(editor).empty());
}

TEST_CASE(searchAll)
{
    Editor editor;
    editor.text = "Alpha beta alpha\nGamma ALPHA";
    std::vector<Word> words(4);
    words[0].text = "Alpha";
    words[1].text = "beta";
    words[2].text = "alpha!";
    words[3].text = "other";

    Search search;
    search.query = "alpha";
    updateSearch(search, editor, words);

    CHECK_EQ(search.matches, (std::vector<int>{ 0, 11, 23 }));
    CHECK_EQ(search.lineMatches,
             (std::vector<std::vector<int>>{ { 0, 11 }, { 6 } }));
    CHECK_EQ(search.wordMatches, (std::vector<int>{ 0, 2 }));
}

TEST_CASE(searchEmpty)
{
    Editor editor;
    editor.text = "needle";
    std::vector<Word> words(1);
    words[0].text = "needle";

    Search search;
    search.query = "needle";
    updateSearch(search, editor, words);
    REQUIRE(!search.matches.empty());
    REQUIRE(!search.lineMatches.empty());
    REQUIRE(!search.wordMatches.empty());

    search.query.clear();
    updateSearch(search, editor, words);

    CHECK(search.matches.empty());
    CHECK(search.lineMatches.empty());
    CHECK(search.wordMatches.empty());
}

TEST_CASE(searchWordsIgnoreCase)
{
    Editor editor;
    editor.text = "Nothing here";
    std::vector<Word> words(2);
    words[0].text = "HELLO";
    words[1].text = "world";

    Search search;
    search.query = "hello";
    updateSearch(search, editor, words);

    CHECK(search.matches.empty());
    CHECK_EQ(search.wordMatches, (std::vector<int>{ 0 }));
}
