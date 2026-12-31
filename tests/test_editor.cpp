#include "test_framework.hpp"
#include "editor.hpp"
#include "raylib.h"
#include <cmath>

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

TEST_CASE(completionInMiddleOfWordIsEmpty)
{
    Editor editor;
    editor.text = "print\npri";
    editor.cursor = 2; // inside print
    CHECK(completionOptionsFor(editor).empty());

    editor.cursor = 6; // at the start of the second line
    CHECK(completionOptionsFor(editor).empty());

    editor.cursor = (int)editor.text.size();
    CHECK_EQ(completionOptionsFor(editor),
             (std::vector<std::string>{ "print" }));
}

TEST_CASE(completionDeduplicatesWords)
{
    Editor editor;
    editor.text = "total total\ntot";
    editor.cursor = (int)editor.text.size();
    CHECK_EQ(completionOptionsFor(editor),
             (std::vector<std::string>{ "total" }));
}

TEST_CASE(completionStopsAtTwentyWords)
{
    Editor editor;
    for (int i = 0; i < 25; i++)
        editor.text += "word" + std::to_string(i) + " ";
    editor.text += "wor";
    editor.cursor = (int)editor.text.size();

    std::vector<std::string> options = completionOptionsFor(editor);
    CHECK_EQ(options.size(), std::size_t(20));
    CHECK_EQ(options.front(), std::string("word0"));
}

TEST_CASE(applyCompletionUsesSelection)
{
    Editor editor;
    editor.text = "al";
    editor.cursor = 2;
    editor.completionSelection = 1;
    applyCompletion(editor, { "alpha", "alpine" });

    CHECK_EQ(editor.text, std::string("alpine"));
    CHECK_EQ(editor.cursor, 6);
    CHECK_EQ(editor.selectionAnchor, -1);
    CHECK_EQ(editor.completionSelection, 0);
}

TEST_CASE(applyCompletionIgnoresEmptyList)
{
    Editor editor;
    editor.text = "hello";
    editor.cursor = 2;
    applyCompletion(editor, {});

    CHECK_EQ(editor.text, std::string("hello"));
    CHECK_EQ(editor.cursor, 2);
}

TEST_CASE(applyCompletionReplacesWholeWord)
{
    Editor editor;
    editor.text = "return\nret";
    editor.cursor = (int)editor.text.size();
    editor.completionSelection = 0;
    applyCompletion(editor, completionOptionsFor(editor));

    CHECK_EQ(editor.text, std::string("return\nreturn"));
    CHECK_EQ(editor.cursor, (int)editor.text.size());
}

TEST_CASE(indentEditorInsertsSpaces)
{
    Editor editor;
    editor.text = "abc";
    editor.cursor = 0;
    indentEditor(editor);

    CHECK_EQ(editor.text, std::string("    abc"));
    CHECK_EQ(editor.cursor, 4);
}

TEST_CASE(indentEditorIgnoresCollapsedSelection)
{
    Editor editor;
    editor.text = "abc";
    editor.cursor = 2;
    editor.selectionAnchor = 2;
    indentEditor(editor);

    CHECK_EQ(editor.text, std::string("ab    c"));
    CHECK_EQ(editor.cursor, 6);
}

TEST_CASE(indentEditorIndentsSelectedLines)
{
    Editor editor;
    editor.text = "one\ntwo";
    editor.selectionAnchor = 0;
    editor.cursor = 7;
    indentEditor(editor);

    CHECK_EQ(editor.text, std::string("    one\n    two"));
    CHECK_EQ(editor.cursor, 15);
    CHECK_EQ(editor.selectionAnchor, 4);
}

TEST_CASE(indentEditorSkipsLineAtSelectionEnd)
{
    Editor editor;
    editor.text = "one\ntwo";
    editor.selectionAnchor = 0;
    editor.cursor = 4;
    indentEditor(editor);

    CHECK_EQ(editor.text, std::string("    one\ntwo"));
    CHECK_EQ(editor.cursor, 8);
    CHECK_EQ(editor.selectionAnchor, 4);
}

TEST_CASE(insertNewLineIndentKeepsIndent)
{
    Editor editor;
    editor.text = "    foo";
    editor.cursor = (int)editor.text.size();
    insertNewLineIndent(editor);

    CHECK_EQ(editor.text, std::string("    foo\n    "));
    CHECK_EQ(editor.cursor, (int)editor.text.size());
}

TEST_CASE(insertNewLineIndentAfterBrace)
{
    Editor editor;
    editor.text = "    if (x) {";
    editor.cursor = (int)editor.text.size();
    insertNewLineIndent(editor);

    CHECK_EQ(editor.text, std::string("    if (x) {\n        "));
    CHECK_EQ(editor.cursor, (int)editor.text.size());
}

TEST_CASE(insertNewLineIndentReplacesSelection)
{
    Editor editor;
    editor.text = "abc";
    editor.selectionAnchor = 0;
    editor.cursor = 3;
    insertNewLineIndent(editor);

    CHECK_EQ(editor.text, std::string("\n"));
    CHECK_EQ(editor.cursor, 1);
    CHECK_EQ(editor.selectionAnchor, -1);
}

TEST_CASE(maxEditorScrollShortFileIsZero)
{
    Editor editor;
    editor.text = "one\ntwo";
    CHECK_EQ(maxEditorScroll(editor, 900, false), 0.0f);
}

TEST_CASE(maxEditorScrollGrowsWithLines)
{
    Editor editor;
    editor.text = std::string(99, '\n'); // 100 lines

    float usable = 900 - Constants::STATUS_BAR_HEIGHT - Constants::PAD - Constants::TOP_PADDING;
    CHECK(std::fabs(maxEditorScroll(editor, 900, false) -
                    (100 * editor.lineHeight() - usable)) < 0.01f);

    float usableWithSearch = 900 - Constants::STATUS_BAR_HEIGHT - Constants::PAD -
                             Constants::SEARCH_BAR_EXTRA_PADDING * 2.0f;
    CHECK(std::fabs(maxEditorScroll(editor, 900, true) -
                    (100 * editor.lineHeight() - usableWithSearch)) < 0.01f);
}

TEST_CASE(scrollbarThumbFollowsScroll)
{
    Editor editor;
    editor.text = std::string(99, '\n');

    Rectangle track = editorScrollbarTrack(1440, 900, false);
    CHECK_EQ(track.x, 1440.0f - Constants::SCROLLBAR_WIDTH - Constants::SCROLLBAR_MARGIN);
    CHECK_EQ(track.y, Constants::PAD + Constants::TOP_PADDING);

    editor.scroll = 0.0f;
    Rectangle top = editorScrollbarThumb(editor, 1440, 900, false);
    CHECK_EQ(top.y, track.y);
    CHECK(top.height >= Constants::SCROLLBAR_MIN_THUMB);
    CHECK(top.height < track.height);

    float maxScroll = maxEditorScroll(editor, 900, false);
    editor.scroll = maxScroll;
    Rectangle bottom = editorScrollbarThumb(editor, 1440, 900, false);
    CHECK(std::fabs(bottom.y + bottom.height - (track.y + track.height)) < 0.01f);

    // short files do not show a thumb
    Editor small;
    small.text = "one";
    CHECK_EQ(editorScrollbarThumb(small, 1440, 900, false).height, 0.0f);
}
