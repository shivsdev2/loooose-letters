#pragma once

#include "types.hpp"

struct Font;

void handleFontMenu(FontManager& fontManager);

void drawFontMenu(FontManager& fontManager, const Font& currentFont, int screenWidth, int screenHeight);
