#include "rendering.hpp"
#include "utils.hpp"
#include "editor.hpp"
#include "raylib.h"
#include <algorithm>

void drawSearch(const Search& search, const Font& font, int width)
{
    float x = 30, y = 58, w = width - 60, h = 42;

    DrawRectangleRounded({ x, y, w, h }, 0.3f, 8, Color{35, 37, 44, 255});

    const char* text = search.query.empty() ? "search..." : search.query.c_str();
    Color color = search.query.empty() ? Color{100, 105, 115, 255}
                                       : Color{220, 222, 230, 255};
    DrawTextEx(font, text, {x + 10, y + 9}, 20, 1, color);

    if ((int)(GetTime() * Constants::CURSOR_BLINK_RATE) % 2 == 0)
    {
        std::string before = search.query.substr(0, search.cursor);
        float cursorX = x + 10 + MeasureTextEx(font, before.c_str(), 20, 1).x;
        DrawLineEx({cursorX, y + 8}, {cursorX, y + 32}, 2, RAYWHITE);
    }

    int matches = (int)search.matches.size();
    const char* count = TextFormat("%d match%s", matches, matches == 1 ? "" : "es");
    Vector2 size = MeasureTextEx(font, count, 16, 1);
    DrawTextEx(font, count, {x + w - size.x - 10, y + 11}, 16, 1, Color{150, 200, 150, 255});
}

void drawEditor(const Editor& editor, const Search& search, const Font& font, int screenHeight,
                bool showCursor)
{
    const std::vector<std::string>& lines = editor.lines();

    float top = Constants::PAD + Constants::TOP_PADDING - editor.scroll;
    if (search.open) top += Constants::SEARCH_BAR_EXTRA_PADDING;
    float bottomLimit = screenHeight - Constants::STATUS_BAR_HEIGHT;
    int cursorLine = editor.lineOf(editor.cursor);
    bool hasSelection = editor.selectionAnchor >= 0 && editor.selectionAnchor != editor.cursor;
    int selFrom = std::min(editor.selectionAnchor, editor.cursor);
    int selTo = std::max(editor.selectionAnchor, editor.cursor);

    DrawLine(Constants::TEXT_LEFT - Constants::LINE_NUMBER_MARGIN, top,
             Constants::TEXT_LEFT - Constants::LINE_NUMBER_MARGIN, bottomLimit,
             Color{45, 47, 54, 255});

    int docStart = 0;
    for (int i = 0; i < (int)lines.size(); i++)
    {
        float y = top + i * editor.lineHeight();
        if (y + editor.fontSize < 0 || y > screenHeight ||
            y + editor.fontSize > bottomLimit + 1.0f)
        {
            docStart += (int)lines[i].size() + 1;
            continue;
        }

        const char* lineNumber = TextFormat("%d", i + 1);
        Vector2 lineNumberSize = MeasureTextEx(font, lineNumber, Constants::LINE_NUMBER_FONT_SIZE, 1);
        bool currentLine = i == cursorLine;
        if (currentLine)
            DrawRectangle(Constants::PAD, y, GetScreenWidth() - Constants::PAD * 2, editor.fontSize,
                          Color{27, 30, 36, 255});

        if (hasSelection)
        {
            int lineLength = (int)lines[i].size();
            int localStart = std::max(0, selFrom - docStart);
            int localEnd = std::min(lineLength, selTo - docStart);
            if (localEnd > localStart)
            {
                std::string before = lines[i].substr(0, localStart);
                std::string selected = lines[i].substr(localStart, localEnd - localStart);
                float x = Constants::TEXT_LEFT +
                    MeasureTextEx(font, before.c_str(), editor.fontSize, 1).x;
                float width = MeasureTextEx(font, selected.c_str(), editor.fontSize, 1).x;
                DrawRectangle(x, y, width, editor.fontSize, Color{55, 92, 130, 180});
            }

            if (i + 1 < (int)lines.size() &&
                selFrom <= docStart + lineLength &&
                selTo > docStart + lineLength)
            {
                float x = Constants::TEXT_LEFT +
                    MeasureTextEx(font, lines[i].c_str(), editor.fontSize, 1).x;
                float width = MeasureTextEx(font, " ", editor.fontSize, 1).x;
                DrawRectangle(x, y, width, editor.fontSize, Color{55, 92, 130, 180});
            }
        }

        DrawTextEx(font, lineNumber,
                   {Constants::TEXT_LEFT - 22 - lineNumberSize.x,
                    y + (editor.fontSize - lineNumberSize.y) / 2},
                   Constants::LINE_NUMBER_FONT_SIZE, 1,
                   currentLine ? Color{150, 180, 220, 255} : Color{90, 94, 104, 255});

        if (!search.query.empty() && i < (int)search.lineMatches.size())
        {
            for (int pos : search.lineMatches[i])
            {
                if (pos < 0 || pos + (int)search.query.size() > (int)lines[i].size()) continue;

                std::string before = lines[i].substr(0, pos);
                std::string matched = lines[i].substr(pos, search.query.size());

                float x = Constants::TEXT_LEFT + MeasureTextEx(font, before.c_str(), editor.fontSize, 1).x;
                float width = MeasureTextEx(font, matched.c_str(), editor.fontSize, 1).x;

                DrawRectangle(x, y, width, editor.fontSize, Color{90, 80, 30, 200});
            }
        }

        if (!lines[i].empty())
            DrawTextEx(font, lines[i].c_str(), {Constants::TEXT_LEFT, y}, editor.fontSize, 1,
                       Color{220, 222, 230, 255});
        docStart += (int)lines[i].size() + 1;
    }

    bool cursorVisible = showCursor &&
        (search.open || (int)(GetTime() * Constants::CURSOR_BLINK_RATE) % 2 == 0);
    if (cursorVisible) {
        int start = editor.lineStart(editor.cursor);
        std::string before = editor.text.substr(start, editor.cursor - start);
        float x = Constants::TEXT_LEFT + MeasureTextEx(font, before.c_str(), editor.fontSize, 1).x;
        float y = top + editor.lineOf(editor.cursor) * editor.lineHeight();
        if (y + editor.fontSize <= bottomLimit + 1.0f && y >= -editor.fontSize)
            DrawLineEx({x, y}, {x, y + editor.fontSize}, 2, Color{175, 205, 245, 255});
    }
}

void drawWords(const std::vector<Word>& words, const Search& search, const Editor& editor,
               const Font& font, uint64_t fontGen)
{
    for (int i = 0; i < (int)words.size(); i++)
    {
        if (!b2Body_IsValid(words[i].body)) continue;

        b2Vec2 pos = b2Body_GetPosition(words[i].body);
        b2Rot rotation = b2Body_GetRotation(words[i].body);
        float angle = atan2(rotation.s, rotation.c) * RAD2DEG;

        float width = words[i].cachedFontSize == editor.fontSize &&
                              words[i].cachedFontGeneration == fontGen
                          ? words[i].cachedWidth
                          : MeasureTextEx(font, words[i].text.c_str(), editor.fontSize, 1).x;

        bool matched = std::binary_search(search.wordMatches.begin(), search.wordMatches.end(), i);

        if (matched)
            DrawRectanglePro({pos.x * Constants::SCALE, pos.y * Constants::SCALE, width, editor.fontSize},
                             {width / 2, editor.fontSize / 2}, angle,
                             Color{120, 80, 20, 160});

        DrawTextPro(font, words[i].text.c_str(), {pos.x * Constants::SCALE, pos.y * Constants::SCALE},
                    {width / 2, editor.fontSize / 2}, angle, editor.fontSize, 1,
                    matched ? Color{255, 230, 150, 255} : Color{235, 190, 110, 255});
    }
}
