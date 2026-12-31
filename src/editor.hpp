#pragma once

#include "types.hpp"
#include <string>
#include <vector>

struct Font;

void handleEditor(Editor& editor, Search& search, const Font& font,
                  b2WorldId world, std::vector<Word>& words, bool physicsEnabled);

void handleSearch(Search& search, Editor& editor, std::vector<Word>& words);

void updateSearch(Search& search, Editor& editor, std::vector<Word>& words);

std::vector<std::string> splitLines(const std::string& text);
std::string completionFor(const Editor& editor);
std::vector<std::string> completionOptionsFor(const Editor& editor);
void applyCompletion(Editor& editor, const std::vector<std::string>& completions);
void indentEditor(Editor& editor);
void insertNewLineIndent(Editor& editor);

float maxEditorScroll(const Editor& editor, int screenHeight, bool searchOpen);
Rectangle editorScrollbarTrack(int screenWidth, int screenHeight, bool searchOpen);
Rectangle editorScrollbarThumb(const Editor& editor, int screenWidth, int screenHeight, bool searchOpen);
