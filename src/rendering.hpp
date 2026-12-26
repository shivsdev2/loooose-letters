#pragma once

#include "types.hpp"
#include <cstdint>

struct Font;

void drawSearch(const Search& search, const Font& font, int width);

void drawEditor(const Editor& editor, const Search& search, const Font& font, int screenHeight,
                bool showCursor);

void drawWords(const std::vector<Word>& words, const Search& search, const Editor& editor,
               const Font& font, uint64_t fontGen);
