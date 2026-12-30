#include "rendering.hpp"
#include "utils.hpp"
#include "editor.hpp"
#include "raylib.h"
#include <algorithm>
#include <cctype>

namespace
{
enum class SyntaxLanguage
{
    PlainText,
    CStyle,
    Python,
    HashComments,
    Json
};

SyntaxLanguage languageForPath(const std::string& path)
{
    std::size_t dot = path.find_last_of('.');
    std::size_t separator = path.find_last_of("/\\");
    if (dot == std::string::npos ||
        (separator != std::string::npos && dot < separator))
        return SyntaxLanguage::PlainText;

    std::string extension = path.substr(dot);
    std::transform(extension.begin(), extension.end(), extension.begin(),
                   [](unsigned char c) { return static_cast<char>(std::tolower(c)); });

    if (extension == ".c" || extension == ".h" || extension == ".cc" ||
        extension == ".cpp" || extension == ".cxx" || extension == ".hpp" ||
        extension == ".hh" || extension == ".hxx" || extension == ".js" ||
        extension == ".jsx" || extension == ".ts" || extension == ".tsx" ||
        extension == ".java" || extension == ".cs" || extension == ".go" ||
        extension == ".rs")
        return SyntaxLanguage::CStyle;
    if (extension == ".py" || extension == ".pyw")
        return SyntaxLanguage::Python;
    if (extension == ".sh" || extension == ".bash" || extension == ".yaml" ||
        extension == ".yml" || extension == ".toml")
        return SyntaxLanguage::HashComments;
    if (extension == ".json" || extension == ".jsonc")
        return SyntaxLanguage::Json;
    return SyntaxLanguage::PlainText;
}

bool isCodeIdentifier(char c)
{
    return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') ||
           (c >= '0' && c <= '9') || c == '_';
}

bool beginsSyntaxToken(const std::string& line, std::size_t i)
{
    char c = line[i];
    return isCodeIdentifier(c) || c == '"' || c == '\'' ||
           line.compare(i, 2, "//") == 0 || line.compare(i, 2, "/*") == 0 ||
           (c == '#' && line.find_first_not_of(" \t") == i);
}

bool isKeyword(const std::string& word, SyntaxLanguage language)
{
    if (language == SyntaxLanguage::Json)
        return word == "true" || word == "false" || word == "null";
    if (language == SyntaxLanguage::HashComments)
        return false;

    static const char* cKeywords[] = {
        "alignas", "auto", "bool", "break", "case", "catch", "char", "class",
        "const", "constexpr", "continue", "default", "do", "double", "else",
        "enum", "explicit", "extern", "false", "float", "for", "friend", "if",
        "inline", "int", "long", "namespace", "new", "nullptr", "private",
        "protected", "public", "return", "short", "signed", "sizeof", "static",
        "struct", "switch", "template", "this", "throw", "true", "try", "typedef",
        "typename", "union", "unsigned", "using", "virtual", "void", "volatile",
        "while"
    };
    static const char* pythonKeywords[] = {
        "and", "as", "assert", "async", "await", "break", "class", "continue",
        "def", "del", "elif", "else", "except", "False", "finally", "for",
        "from", "global", "if", "import", "in", "is", "lambda", "None",
        "nonlocal", "not", "or", "pass", "raise", "return", "True", "try",
        "while", "with", "yield"
    };
    const char* const* keywords = language == SyntaxLanguage::Python
        ? pythonKeywords : cKeywords;
    std::size_t count = language == SyntaxLanguage::Python
        ? sizeof(pythonKeywords) / sizeof(pythonKeywords[0])
        : sizeof(cKeywords) / sizeof(cKeywords[0]);
    for (std::size_t i = 0; i < count; i++)
        if (word == keywords[i]) return true;
    return false;
}

void advanceBlockCommentState(const std::string& line, bool& inBlockComment)
{
    for (std::size_t i = 0; i < line.size();)
    {
        if (inBlockComment)
        {
            std::size_t end = line.find("*/", i);
            if (end == std::string::npos) return;
            i = end + 2;
            inBlockComment = false;
        }
        else if (line.compare(i, 2, "//") == 0)
            return;
        else if (line.compare(i, 2, "/*") == 0)
        {
            inBlockComment = true;
            i += 2;
        }
        else if (line[i] == '"' || line[i] == '\'')
        {
            char quote = line[i++];
            while (i < line.size())
            {
                if (line[i] == '\\' && i + 1 < line.size())
                    i += 2;
                else if (line[i++] == quote)
                    break;
            }
        }
        else
            i++;
    }
}

void drawSyntaxLine(const Font& font, const std::string& line, float x, float y,
                    float fontSize, SyntaxLanguage language, bool& inBlockComment)
{
    const Color normal{220, 222, 230, 255};
    const Color keyword{120, 180, 255, 255};
    const Color function{205, 160, 255, 255};
    const Color string{145, 210, 155, 255};
    const Color number{245, 180, 115, 255};
    const Color comment{125, 145, 135, 255};
    const Color preprocessor{235, 155, 195, 255};

    if (language == SyntaxLanguage::PlainText)
    {
        DrawTextEx(font, line.c_str(), {x, y}, fontSize, 1, normal);
        return;
    }

    std::size_t i = 0;
    while (i < line.size())
    {
        std::size_t start = i;
        Color color = normal;

        if (inBlockComment)
        {
            std::size_t end = line.find("*/", i);
            color = comment;
            if (end == std::string::npos)
                i = line.size();
            else
            {
                i = end + 2;
                inBlockComment = false;
            }
        }
        else if (language == SyntaxLanguage::CStyle &&
                 line.compare(i, 2, "//") == 0)
        {
            color = comment;
            i = line.size();
        }
        else if (language == SyntaxLanguage::CStyle &&
                 line.compare(i, 2, "/*") == 0)
        {
            color = comment;
            std::size_t end = line.find("*/", i + 2);
            if (end == std::string::npos)
            {
                i = line.size();
                inBlockComment = true;
            }
            else i = end + 2;
        }
        else if ((language == SyntaxLanguage::Python ||
                  language == SyntaxLanguage::HashComments) && line[i] == '#')
        {
            color = comment;
            i = line.size();
        }
        else if (line[i] == '"' || line[i] == '\'')
        {
            color = string;
            char quote = line[i++];
            while (i < line.size())
            {
                if (line[i] == '\\' && i + 1 < line.size())
                    i += 2;
                else if (line[i++] == quote)
                    break;
            }
        }
        else if (line[i] >= '0' && line[i] <= '9')
        {
            color = number;
            while (i < line.size() &&
                   (isCodeIdentifier(line[i]) || line[i] == '.'))
                i++;
        }
        else if ((line[i] >= 'a' && line[i] <= 'z') ||
                 (line[i] >= 'A' && line[i] <= 'Z') || line[i] == '_')
        {
            while (i < line.size() && isCodeIdentifier(line[i])) i++;
            std::string word = line.substr(start, i - start);
            if (isKeyword(word, language))
                color = keyword;
            else
            {
                std::size_t next = i;
                while (next < line.size() && (line[next] == ' ' || line[next] == '\t')) next++;
                if (next < line.size() && line[next] == '(') color = function;
            }
        }
        else if (language == SyntaxLanguage::CStyle && line[i] == '#' &&
                 line.find_first_not_of(" \t") == i)
        {
            color = preprocessor;
            i = line.size();
        }
        else
        {
            i++;
            while (i < line.size() && !beginsSyntaxToken(line, i)) i++;
        }

        std::string chunk = line.substr(start, i - start);
        DrawTextEx(font, chunk.c_str(), {x, y}, fontSize, 1, color);
        x += MeasureTextEx(font, chunk.c_str(), fontSize, 1).x;
    }
}
}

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
    bool inBlockComment = false;
    SyntaxLanguage language = languageForPath(editor.filePath);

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
            if (language == SyntaxLanguage::CStyle)
                advanceBlockCommentState(lines[i], inBlockComment);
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
            drawSyntaxLine(font, lines[i], Constants::TEXT_LEFT, y, editor.fontSize,
                           language, inBlockComment);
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

    if (!hasSelection)
    {
        std::vector<std::string> completions = completionOptionsFor(editor);
        if (!completions.empty())
        {
            std::string before = editor.text.substr(editor.lineStart(editor.cursor),
                                                    editor.cursor - editor.lineStart(editor.cursor));
            float cursorX = Constants::TEXT_LEFT +
                MeasureTextEx(font, before.c_str(), editor.fontSize, 1).x;
            float cursorY = top + editor.lineOf(editor.cursor) * editor.lineHeight();
            int selected = std::clamp(editor.completionSelection, 0,
                                      (int)completions.size() - 1);
            int visibleCount = std::min(6, (int)completions.size());
            int first = std::clamp(selected - visibleCount + 1, 0,
                                   (int)completions.size() - visibleCount);
            float rowHeight = std::max(24.0f, editor.fontSize * 0.9f);
            float popupHeight = visibleCount * rowHeight + 8.0f;
            float popupWidth = 180.0f;
            for (int i = first; i < first + visibleCount; i++)
                popupWidth = std::max(popupWidth,
                    MeasureTextEx(font, completions[i].c_str(),
                                  std::min(editor.fontSize * 0.65f, 24.0f), 1).x + 20.0f);
            popupWidth = std::min(popupWidth, (float)GetScreenWidth() - 24.0f);
            float popupX = std::clamp(cursorX, 12.0f,
                                      (float)GetScreenWidth() - popupWidth - 12.0f);

            float viewportTop = Constants::PAD + Constants::TOP_PADDING +
                (search.open ? Constants::SEARCH_BAR_EXTRA_PADDING : 0.0f);
            float spaceAbove = cursorY - viewportTop;
            float spaceBelow = bottomLimit - cursorY - editor.fontSize;
            bool below = spaceBelow >= popupHeight || spaceBelow >= spaceAbove;
            float popupY = below ? cursorY + editor.fontSize + 4.0f
                                 : cursorY - popupHeight - 4.0f;
            popupY = std::clamp(popupY, viewportTop,
                                std::max(viewportTop, bottomLimit - popupHeight));

            DrawRectangleRounded({popupX, popupY, popupWidth, popupHeight},
                                 0.12f, 6, Color{28, 31, 38, 255});
            DrawRectangleRoundedLinesEx({popupX, popupY, popupWidth, popupHeight},
                                        0.12f, 6, 1, Color{74, 82, 98, 255});
            float textSize = std::min(editor.fontSize * 0.65f, 24.0f);
            for (int row = 0; row < visibleCount; row++)
            {
                int option = first + row;
                float rowY = popupY + 4.0f + row * rowHeight;
                bool active = option == selected;
                if (active)
                    DrawRectangleRounded({popupX + 3.0f, rowY,
                                          popupWidth - 6.0f, rowHeight},
                                         0.12f, 4, Color{54, 91, 145, 255});
                DrawTextEx(font, completions[option].c_str(),
                           {popupX + 10.0f, rowY + (rowHeight - textSize) / 2.0f},
                           textSize, 1,
                           active ? Color{242, 245, 250, 255}
                                  : Color{196, 202, 214, 255});
            }
        }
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
