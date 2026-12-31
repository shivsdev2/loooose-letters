#include "editor.hpp"
#include "utils.hpp"
#include "physics.hpp"
#include "raylib.h"
#include <algorithm>

void Editor::clampCursor()
{
    cursor = std::max(0, std::min(cursor, (int)text.size()));
}

int Editor::lineStart(int pos) const
{
    if (pos <= 0) return 0;
    int p = (int)text.rfind('\n', pos - 1);
    return p < 0 ? 0 : p + 1;
}

int Editor::lineEnd(int pos) const
{
    int p = (int)text.find('\n', pos);
    return p < 0 ? (int)text.size() : p;
}

int Editor::lineOf(int pos) const
{
    int line = 0;
    for (int i = 0; i < pos && i < (int)text.size(); i++)
        if (text[i] == '\n') line++;
    return line;
}

const std::vector<std::string>& Editor::lines() const
{
    if (!lineCacheValid || lineCacheText != text)
    {
        lineCache = splitLines(text);
        lineCacheText = text;
        lineCacheValid = true;
    }
    return lineCache;
}

float maxEditorScroll(const Editor& editor, int screenHeight, bool searchOpen)
{
    int lineCount = (int)std::count(editor.text.begin(), editor.text.end(), '\n') + 1;
    float contentHeight = lineCount * editor.lineHeight();
    float topPad = Constants::PAD +
        (searchOpen ? Constants::SEARCH_BAR_EXTRA_PADDING * 2.0f : Constants::TOP_PADDING);
    float usableHeight = screenHeight - Constants::STATUS_BAR_HEIGHT - topPad;
    return std::max(0.0f, contentHeight - usableHeight);
}

Rectangle editorScrollbarTrack(int screenWidth, int screenHeight, bool searchOpen)
{
    float top = Constants::PAD + Constants::TOP_PADDING +
        (searchOpen ? Constants::SEARCH_BAR_EXTRA_PADDING : 0.0f);
    float height = screenHeight - Constants::STATUS_BAR_HEIGHT - top;
    return {screenWidth - Constants::SCROLLBAR_WIDTH - Constants::SCROLLBAR_MARGIN,
            top, Constants::SCROLLBAR_WIDTH, std::max(0.0f, height)};
}

Rectangle editorScrollbarThumb(const Editor& editor, int screenWidth, int screenHeight,
                               bool searchOpen)
{
    Rectangle track = editorScrollbarTrack(screenWidth, screenHeight, searchOpen);
    float maxScroll = maxEditorScroll(editor, screenHeight, searchOpen);
    if (maxScroll <= 0.0f) return {0, 0, 0, 0};

    float contentHeight = track.height + maxScroll;
    float thumbHeight = std::max(Constants::SCROLLBAR_MIN_THUMB,
                                 track.height * track.height / contentHeight);
    thumbHeight = std::min(thumbHeight, track.height);
    float ratio = std::clamp(editor.scroll / maxScroll, 0.0f, 1.0f);
    return {track.x, track.y + (track.height - thumbHeight) * ratio,
            track.width, thumbHeight};
}

void updateSearch(Search& search, Editor& editor, std::vector<Word>& words)
{
    search.matches.clear();
    search.wordMatches.clear();
    search.lineMatches.clear();
    if (search.query.empty()) return;

    search.matches = findText(editor.text, search.query);

    const std::vector<std::string>& lines = editor.lines();
    search.lineMatches.reserve(lines.size());
    for (const auto& line : lines)
        search.lineMatches.push_back(findText(line, search.query));

    for (int i = 0; i < (int)words.size(); i++)
        if (containsText(words[i].text, search.query))
            search.wordMatches.push_back(i);
}

namespace
{
constexpr std::size_t MAX_UNDO = 100;

void trimWords(std::vector<Word>& words, std::size_t count)
{
    while (words.size() > count)
    {
        if (b2Body_IsValid(words.back().body)) b2DestroyBody(words.back().body);
        words.pop_back();
    }
}

void restore(Editor& editor, std::vector<Word>& words, const TextSnapshot& snap)
{
    editor.text = snap.text;
    editor.cursor = snap.cursor;
    editor.selectionAnchor = snap.selectionAnchor;
    editor.clampCursor();
    trimWords(words, snap.wordCount);
}

bool hasSel(const Editor& editor)
{
    return editor.selectionAnchor >= 0 && editor.selectionAnchor != editor.cursor;
}

int selStart(const Editor& editor)
{
    return std::min(editor.selectionAnchor, editor.cursor);
}

int selEnd(const Editor& editor)
{
    return std::max(editor.selectionAnchor, editor.cursor);
}

void eraseSel(Editor& editor)
{
    if (!hasSel(editor)) return;
    int start = selStart(editor);
    editor.text.erase(start, selEnd(editor) - start);
    editor.cursor = start;
    editor.selectionAnchor = -1;
}

void startSelect(Editor& editor, bool extend)
{
    if (extend)
    {
        if (editor.selectionAnchor < 0)
            editor.selectionAnchor = editor.cursor;
    }
    else
        editor.selectionAnchor = -1;
}

bool isSep(char c)
{
    return c == ' ' || c == '\t' || c == '\n';
}

bool isIdent(char c)
{
    return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') ||
           (c >= '0' && c <= '9') || c == '_';
}

// what we put after an opening bracket or quote
char closerFor(char c)
{
    if (c == '(') return ')';
    if (c == '[') return ']';
    if (c == '{') return '}';
    if (c == '"') return '"';
    if (c == '\'') return '\'';
    return 0;
}

bool isCloser(char c)
{
    return c == ')' || c == ']' || c == '}' || c == '"' || c == '\'';
}

// words from the file that start with the part we are typing
std::vector<std::string> scanCompletions(const Editor& editor)
{
    std::vector<std::string> completions;
    int start = editor.cursor;
    while (start > 0 && isIdent(editor.text[start - 1])) start--;
    if (start == editor.cursor) return completions;
    // cursor is in the middle of a word, dont pop the list up
    if (editor.cursor < (int)editor.text.size() && isIdent(editor.text[editor.cursor]))
        return completions;

    std::string prefix = editor.text.substr(start, editor.cursor - start);
    for (int i = 0; i < (int)editor.text.size();)
    {
        if (!isIdent(editor.text[i])) { i++; continue; }

        int wordStart = i;
        while (i < (int)editor.text.size() && isIdent(editor.text[i])) i++;
        int length = i - wordStart;
        if (length > (int)prefix.size() &&
            editor.text.compare(wordStart, prefix.size(), prefix) == 0)
        {
            std::string candidate = editor.text.substr(wordStart, length);
            if (std::find(completions.begin(), completions.end(), candidate) == completions.end())
                completions.push_back(candidate);
            if (completions.size() == 20) break;
        }
    }
    return completions;
}

int prevWordStart(const Editor& editor)
{
    int start = editor.cursor;
    while (start > 0 && isSep(editor.text[start - 1])) start--;
    while (start > 0 && !isSep(editor.text[start - 1])) start--;
    return start;
}

int nextWordEnd(const Editor& editor)
{
    int end = editor.cursor;
    while (end < (int)editor.text.size() && isSep(editor.text[end])) end++;
    while (end < (int)editor.text.size() && !isSep(editor.text[end])) end++;
    return end;
}

bool cursorFromMouse(Editor& editor, const Font& font, const Search& search)
{
    Vector2 mouse = GetMousePosition();
    float top = Constants::PAD + Constants::TOP_PADDING +
        (search.open ? Constants::SEARCH_BAR_EXTRA_PADDING : 0.0f) - editor.scroll;
    float bottom = GetScreenHeight() - Constants::STATUS_BAR_HEIGHT;
    if (mouse.y < top || mouse.y >= bottom) return false;

    const auto& lines = editor.lines();
    int line = std::clamp((int)((mouse.y - top) / editor.lineHeight()),
                          0, (int)lines.size() - 1);
    int lineOffset = 0;
    for (int i = 0; i < line; i++)
        lineOffset += (int)lines[i].size() + 1;

    const std::string& textLine = lines[line];
    float targetX = mouse.x - Constants::TEXT_LEFT;
    int lo = 0;
    int hi = (int)textLine.size();
    while (lo < hi)
    {
        int mid = lo + (hi - lo) / 2;
        float width = MeasureTextEx(font, textLine.substr(0, mid + 1).c_str(),
                                    editor.fontSize, 1).x;
        if (width < targetX) lo = mid + 1;
        else hi = mid;
    }

    int column = lo;
    if (lo > 0 && lo < (int)textLine.size())
    {
        float before = MeasureTextEx(font, textLine.substr(0, lo).c_str(),
                                     editor.fontSize, 1).x;
        float after = MeasureTextEx(font, textLine.substr(0, lo + 1).c_str(),
                                    editor.fontSize, 1).x;
        if (targetX < (before + after) / 2.0f) column = lo - 1;
    }
    editor.cursor = lineOffset + column;
    return true;
}

void dropLastWord(Editor& editor, const Font& font, b2WorldId world, std::vector<Word>& words)
{
    int end = editor.cursor - 1;
    while (end >= 0 && (editor.text[end] == ' ' || editor.text[end] == '\t'))
        end--;

    if (end < 0 || editor.text[end] == '\n') return;

    int start = end;
    while (start >= 0 && editor.text[start] != ' ' &&
           editor.text[start] != '\n' && editor.text[start] != '\t')
        start--;
    start++;

    std::string word = editor.text.substr(start, end - start + 1);
    int lineBegin = editor.lineStart(start);
    std::string before = editor.text.substr(lineBegin, start - lineBegin);
    float x = Constants::TEXT_LEFT + MeasureTextEx(font, before.c_str(), editor.fontSize, 1.0f).x;
    float y = Constants::PAD + Constants::TOP_PADDING - editor.scroll + editor.lineOf(start) * editor.lineHeight();

    dropWord(word, x, y, font, editor, world, words);
    editor.text.erase(start, end - start + 1);
    editor.cursor = start;
}
}

std::vector<std::string> completionOptionsFor(const Editor& editor)
{
    return scanCompletions(editor);
}

std::string completionFor(const Editor& editor)
{
    std::vector<std::string> completions = completionOptionsFor(editor);
    if (completions.empty()) return "";
    return completions[0];
}

void applyCompletion(Editor& editor, const std::vector<std::string>& completions)
{
    if (completions.empty()) return;
    int start = editor.cursor;
    while (start > 0 && isIdent(editor.text[start - 1])) start--;
    std::string prefix = editor.text.substr(start, editor.cursor - start);
    int selected = std::clamp(editor.completionSelection, 0,
                              (int)completions.size() - 1);
    editor.text.replace(start, prefix.size(), completions[selected]);
    editor.cursor = start + (int)completions[selected].size();
    editor.selectionAnchor = -1;
    editor.completionSelection = 0;
}

void insertIndent(Editor& editor)
{
    editor.text.insert(editor.cursor, "    ");
    editor.cursor += 4;
    editor.selectionAnchor = -1;
}

void indentSelection(Editor& editor)
{
    int startSelection = selStart(editor);
    int endSelection = selEnd(editor);
    std::vector<int> lineStarts;
    int line = editor.lineStart(startSelection);
    while (line <= endSelection)
    {
        // a selection that stops at the start of a line does not touch that line
        if (line == endSelection && line > startSelection) break;
        lineStarts.push_back(line);
        int nextLine = (int)editor.text.find('\n', line);
        if (nextLine < 0) break;
        line = nextLine + 1;
    }

    for (auto it = lineStarts.rbegin(); it != lineStarts.rend(); ++it)
        editor.text.insert(*it, "    ");

    int cursorLines = 0;
    int anchorLines = 0;
    for (int lineStart : lineStarts)
    {
        if (lineStart <= editor.cursor) cursorLines++;
        if (lineStart <= editor.selectionAnchor) anchorLines++;
    }
    editor.cursor += cursorLines * 4;
    editor.selectionAnchor += anchorLines * 4;
}

void indentEditor(Editor& editor)
{
    if (hasSel(editor)) indentSelection(editor);
    else insertIndent(editor);
}

void insertNewLineIndent(Editor& editor)
{
    int lineStart = editor.lineStart(editor.cursor);
    std::string indent;
    while (lineStart + (int)indent.size() < (int)editor.text.size())
    {
        char c = editor.text[lineStart + indent.size()];
        if (c != ' ' && c != '\t') break;
        indent += c;
    }

    bool afterBrace = editor.cursor > 0 && editor.text[editor.cursor - 1] == '{';
    if (afterBrace) indent += "    ";

    eraseSel(editor);
    std::string insertion = "\n" + indent;
    editor.text.insert(editor.cursor, insertion);
    editor.cursor += (int)insertion.size();
    editor.selectionAnchor = -1;
    editor.completionSelection = 0;
}

void handleEditor(Editor& editor, Search& search, const Font& font,
                  b2WorldId world, std::vector<Word>& words, bool physicsEnabled)
{
    bool ctrl = IsKeyDown(KEY_LEFT_CONTROL) || IsKeyDown(KEY_RIGHT_CONTROL);
    bool alt = IsKeyDown(KEY_LEFT_ALT) || IsKeyDown(KEY_RIGHT_ALT);
    bool savedUndo = false;
    int startCursor = editor.cursor;
    std::size_t startSize = editor.text.size();

    auto saveUndo = [&]()
    {
        if (savedUndo) return;
        editor.undoHistory.push_back({editor.text, editor.cursor, editor.selectionAnchor, words.size()});
        if (editor.undoHistory.size() > MAX_UNDO)
            editor.undoHistory.erase(editor.undoHistory.begin());
        editor.redoHistory.clear();
        savedUndo = true;
    };

    Vector2 mousePos = GetMousePosition();
    Rectangle scrollbarTrack = editorScrollbarTrack(GetScreenWidth(), GetScreenHeight(), search.open);
    bool onScrollbar = mousePos.x >= scrollbarTrack.x - 2.0f &&
                       mousePos.x <= scrollbarTrack.x + scrollbarTrack.width + Constants::SCROLLBAR_MARGIN &&
                       mousePos.y >= scrollbarTrack.y &&
                       mousePos.y <= scrollbarTrack.y + scrollbarTrack.height;

    if (IsMouseButtonPressed(MOUSE_LEFT_BUTTON)) {
        if (onScrollbar)
            editor.mouseSelecting = false;
        else {
            bool shift = IsKeyDown(KEY_LEFT_SHIFT) || IsKeyDown(KEY_RIGHT_SHIFT);
            int oldCursor = editor.cursor;
            if (!shift) editor.selectionAnchor = -1;
            else if (editor.selectionAnchor < 0) editor.selectionAnchor = oldCursor;
            editor.mouseSelecting = cursorFromMouse(editor, font, search);
            if (editor.mouseSelecting && !shift)
                editor.selectionAnchor = editor.cursor;
        }
    }
    else if (editor.mouseSelecting && IsMouseButtonDown(MOUSE_LEFT_BUTTON))
        cursorFromMouse(editor, font, search);
    else if (editor.mouseSelecting) {
        editor.mouseSelecting = false;
        if (!hasSel(editor)) editor.selectionAnchor = -1;
    }

    if (ctrl)
    {
        editor.backspaceRepeatTimer = 0.0f;
        editor.deleteRepeatTimer = 0.0f;
        editor.arrowRepeatTimer = 0.0f;
        if (alt)
        {
            editor.clampCursor();
            return;
        }

        bool shift = IsKeyDown(KEY_LEFT_SHIFT) || IsKeyDown(KEY_RIGHT_SHIFT);
        if (IsKeyPressed(KEY_A))
        {
            editor.selectionAnchor = 0;
            editor.cursor = (int)editor.text.size();
        }
        if (IsKeyPressed(KEY_C))
        {
            std::string copied = hasSel(editor)
                ? editor.text.substr(selStart(editor), selEnd(editor) - selStart(editor))
                : editor.text;
            SetClipboardText(copied.c_str());
        }

        if (IsKeyPressed(KEY_Z) && !shift && !editor.undoHistory.empty())
        {
            editor.redoHistory.push_back({editor.text, editor.cursor, editor.selectionAnchor, words.size()});
            TextSnapshot snap = editor.undoHistory.back();
            editor.undoHistory.pop_back();
            restore(editor, words, snap);
        }
        else if ((IsKeyPressed(KEY_Y) || (shift && IsKeyPressed(KEY_Z))) &&
                 !editor.redoHistory.empty())
        {
            editor.undoHistory.push_back({editor.text, editor.cursor, editor.selectionAnchor, words.size()});
            TextSnapshot snap = editor.redoHistory.back();
            editor.redoHistory.pop_back();
            restore(editor, words, snap);
        }

        if (IsKeyPressed(KEY_LEFT))
        {
            if (!shift && hasSel(editor))
            {
                editor.cursor = selStart(editor);
                editor.selectionAnchor = -1;
            }
            else
            {
                startSelect(editor, shift);
                editor.cursor = prevWordStart(editor);
            }
        }
        if (IsKeyPressed(KEY_RIGHT))
        {
            if (!shift && hasSel(editor))
            {
                editor.cursor = selEnd(editor);
                editor.selectionAnchor = -1;
            }
            else
            {
                startSelect(editor, shift);
                editor.cursor = nextWordEnd(editor);
            }
        }
        if (IsKeyPressed(KEY_HOME))
        {
            startSelect(editor, shift);
            editor.cursor = 0;
        }
        if (IsKeyPressed(KEY_END))
        {
            startSelect(editor, shift);
            editor.cursor = (int)editor.text.size();
        }
        if (IsKeyPressed(KEY_ZERO)) editor.fontSize = Constants::FONT_SIZE_DEFAULT;

        if (!shift && IsKeyPressed(KEY_BACKSPACE))
        {
            if (hasSel(editor))
            {
                saveUndo();
                eraseSel(editor);
            }
            else
            {
                int start = prevWordStart(editor);
                if (start < editor.cursor)
                {
                    saveUndo();
                    editor.text.erase(start, editor.cursor - start);
                    editor.cursor = start;
                }
            }
        }
        if (!shift && IsKeyPressed(KEY_DELETE))
        {
            if (hasSel(editor))
            {
                saveUndo();
                eraseSel(editor);
            }
            else
            {
                int end = nextWordEnd(editor);
                if (end > editor.cursor)
                {
                    saveUndo();
                    editor.text.erase(editor.cursor, end - editor.cursor);
                }
            }
        }

        if (IsKeyPressed(KEY_X) && hasSel(editor))
        {
            std::string copied = editor.text.substr(selStart(editor), selEnd(editor) - selStart(editor));
            SetClipboardText(copied.c_str());
            saveUndo();
            eraseSel(editor);
        }

        if (IsKeyPressed(KEY_V))
        {
            const char* clipboard = GetClipboardText();
            if (clipboard)
            {
                std::string pasted;
                for (const char* p = clipboard; *p; p++)
                    if (*p != '\r') pasted += *p;
                if (!pasted.empty())
                {
                    saveUndo();
                    eraseSel(editor);
                    editor.text.insert(editor.cursor, pasted);
                    editor.cursor += (int)pasted.size();
                }
            }
        }

        editor.clampCursor();
        return;
    }

    if (IsKeyPressed(KEY_TAB))
    {
        std::vector<std::string> completions;
        if (!hasSel(editor)) completions = completionOptionsFor(editor);
        saveUndo();

        // tab takes the highlighted completion, else it indents
        if (!completions.empty())
            applyCompletion(editor, completions);
        else
            indentEditor(editor);
    }

    int key = GetCharPressed();
    while (key > 0)
    {
        if (key >= 32 && key <= 126)
        {
            // typing the closing char when its already there just steps over it
            if (!hasSel(editor) && isCloser((char)key) &&
                editor.cursor < (int)editor.text.size() &&
                editor.text[editor.cursor] == (char)key)
            {
                editor.cursor++;
                key = GetCharPressed();
                continue;
            }

            saveUndo();
            if (key == ' ' && physicsEnabled && !hasSel(editor))
                dropLastWord(editor, font, world, words);

            char close = closerFor((char)key);
            if (close != 0)
            {
                // wrap the selection if there is one
                if (hasSel(editor))
                {
                    int start = selStart(editor);
                    int end = selEnd(editor);
                    editor.text.insert(end, 1, close);
                    editor.text.insert(start, 1, (char)key);
                    editor.cursor = end + 1;
                }
                else
                {
                    editor.text.insert(editor.cursor, 1, close);
                    editor.text.insert(editor.cursor, 1, (char)key);
                    editor.cursor++;
                }
            }
            else
            {
                eraseSel(editor);
                editor.text.insert(editor.cursor, 1, (char)key);
                editor.cursor++;
            }
            editor.selectionAnchor = -1;
            editor.completionSelection = 0;
        }
        key = GetCharPressed();
    }

    if (IsKeyPressed(KEY_ENTER)) {
        saveUndo();
        insertNewLineIndent(editor);
    }

    float dt = GetFrameTime();
    if (IsKeyPressed(KEY_BACKSPACE))
    {
        if (hasSel(editor))
        {
            saveUndo();
            eraseSel(editor);
        }
        else if (editor.cursor > 0)
        {
            saveUndo();
            editor.text.erase(editor.cursor - 1, 1);
            editor.cursor--;
        }
        editor.backspaceRepeatTimer = Constants::BACKSPACE_INITIAL_DELAY;
    }
    else if (IsKeyDown(KEY_BACKSPACE))
    {
        editor.backspaceRepeatTimer -= dt;
        if (editor.backspaceRepeatTimer <= 0.0f)
        {
            if (hasSel(editor))
            {
                saveUndo();
                eraseSel(editor);
            }
            else if (editor.cursor > 0)
            {
                saveUndo();
                editor.text.erase(editor.cursor - 1, 1);
                editor.cursor--;
            }
            editor.backspaceRepeatTimer = Constants::BACKSPACE_REPEAT_DELAY;
        }
    }
    else editor.backspaceRepeatTimer = 0.0f;

    if (IsKeyPressed(KEY_DELETE))
    {
        if (hasSel(editor))
        {
            saveUndo();
            eraseSel(editor);
        }
        else if (editor.cursor < (int)editor.text.size())
        {
            saveUndo();
            editor.text.erase(editor.cursor, 1);
        }
        editor.deleteRepeatTimer = Constants::DELETE_INITIAL_DELAY;
    }
    else if (IsKeyDown(KEY_DELETE))
    {
        editor.deleteRepeatTimer -= dt;
        if (editor.deleteRepeatTimer <= 0.0f)
        {
            if (hasSel(editor))
            {
                saveUndo();
                eraseSel(editor);
            }
            else if (editor.cursor < (int)editor.text.size())
            {
                saveUndo();
                editor.text.erase(editor.cursor, 1);
            }
            editor.deleteRepeatTimer = Constants::DELETE_REPEAT_DELAY;
        }
    }
    else editor.deleteRepeatTimer = 0.0f;

    bool shift = IsKeyDown(KEY_LEFT_SHIFT) || IsKeyDown(KEY_RIGHT_SHIFT);

    // arrow keys repeat while held down, like backspace and delete
    bool leftPressed = IsKeyPressed(KEY_LEFT);
    bool rightPressed = IsKeyPressed(KEY_RIGHT);
    bool upPressed = IsKeyPressed(KEY_UP);
    bool downPressed = IsKeyPressed(KEY_DOWN);
    bool arrowHeld = IsKeyDown(KEY_LEFT) || IsKeyDown(KEY_RIGHT) ||
                     IsKeyDown(KEY_UP) || IsKeyDown(KEY_DOWN);
    if (leftPressed || rightPressed || upPressed || downPressed)
        editor.arrowRepeatTimer = Constants::ARROW_INITIAL_DELAY;
    else if (arrowHeld)
    {
        editor.arrowRepeatTimer -= dt;
        if (editor.arrowRepeatTimer <= 0.0f)
        {
            editor.arrowRepeatTimer = Constants::ARROW_REPEAT_DELAY;
            if (IsKeyDown(KEY_LEFT)) leftPressed = true;
            if (IsKeyDown(KEY_RIGHT)) rightPressed = true;
            if (IsKeyDown(KEY_UP)) upPressed = true;
            if (IsKeyDown(KEY_DOWN)) downPressed = true;
        }
    }
    else editor.arrowRepeatTimer = 0.0f;

    if (leftPressed)
    {
        if (!shift && hasSel(editor))
        {
            editor.cursor = selStart(editor);
            editor.selectionAnchor = -1;
        }
        else
        {
            startSelect(editor, shift);
            if (editor.cursor > 0) editor.cursor--;
        }
    }
    if (rightPressed)
    {
        if (!shift && hasSel(editor))
        {
            editor.cursor = selEnd(editor);
            editor.selectionAnchor = -1;
        }
        else
        {
            startSelect(editor, shift);
            if (editor.cursor < (int)editor.text.size()) editor.cursor++;
        }
    }

    std::vector<std::string> completions;
    if (!hasSel(editor)) completions = completionOptionsFor(editor);
    if (upPressed)
    {
        if (!completions.empty())
            editor.completionSelection =
                (editor.completionSelection + (int)completions.size() - 1) %
                (int)completions.size();
        else
        {
            startSelect(editor, shift);
            int start = editor.lineStart(editor.cursor);
            int column = editor.cursor - start;
            if (start > 0)
            {
                int previousEnd = start - 1;
                int previousStart = editor.lineStart(previousEnd);
                editor.cursor = std::min(previousStart + column, previousEnd);
            }
        }
    }
    if (downPressed)
    {
        if (!completions.empty())
            editor.completionSelection =
                (editor.completionSelection + 1) % (int)completions.size();
        else
        {
            startSelect(editor, shift);
            int start = editor.lineStart(editor.cursor);
            int column = editor.cursor - start;
            int end = editor.lineEnd(editor.cursor);
            if (end < (int)editor.text.size())
            {
                int nextStart = end + 1;
                int nextEnd = editor.lineEnd(nextStart);
                editor.cursor = std::min(nextStart + column, nextEnd);
            }
        }
    }
    if (IsKeyPressed(KEY_HOME))
    {
        startSelect(editor, shift);
        editor.cursor = editor.lineStart(editor.cursor);
    }
    if (IsKeyPressed(KEY_END))
    {
        startSelect(editor, shift);
        editor.cursor = editor.lineEnd(editor.cursor);
    }

    if (IsKeyPressed(KEY_F2)) editor.fontSize = std::max(Constants::FONT_SIZE_MIN, editor.fontSize - Constants::FONT_SIZE_STEP);
    if (IsKeyPressed(KEY_F3)) editor.fontSize = std::min(Constants::FONT_SIZE_MAX, editor.fontSize + Constants::FONT_SIZE_STEP);

    editor.clampCursor();

    // keep the cursor line in view, but only when typing or moving the cursor,
    // so the mouse wheel can scroll away from it
    if (editor.cursor != startCursor || editor.text.size() != startSize)
    {
        float visibleTop = Constants::PAD + Constants::TOP_PADDING;
        float visibleBottom = GetScreenHeight() - Constants::STATUS_BAR_HEIGHT;
        float cursorY = visibleTop + editor.lineOf(editor.cursor) * editor.lineHeight() -
                        editor.scroll;
        if (cursorY < visibleTop)
            editor.scroll = std::max(0.0f, editor.scroll - (visibleTop - cursorY));
        else if (cursorY + editor.fontSize > visibleBottom)
            editor.scroll += cursorY + editor.fontSize - visibleBottom;
    }
}

void handleSearch(Search& search, Editor& editor, std::vector<Word>& words)
{
    int key = GetCharPressed();
    while (key > 0)
    {
        if (key >= 32 && key <= 126)
        {
            search.query.insert(search.cursor, 1, (char)key);
            search.cursor++;
            updateSearch(search, editor, words);
        }
        key = GetCharPressed();
    }

    if (IsKeyPressed(KEY_BACKSPACE) && search.cursor > 0) {
        search.query.erase(search.cursor - 1, 1);
        search.cursor--;
        updateSearch(search, editor, words);
    }

    if (IsKeyPressed(KEY_DELETE) && search.cursor < (int)search.query.size())
    {
        search.query.erase(search.cursor, 1);
        updateSearch(search, editor, words);
    }

    if (IsKeyPressed(KEY_LEFT) && search.cursor > 0) search.cursor--;
    if (IsKeyPressed(KEY_RIGHT) && search.cursor < (int)search.query.size()) search.cursor++;

    if (IsKeyPressed(KEY_ENTER) && !search.matches.empty())
    {
        search.cycle++;
        if (search.cycle >= (int)search.matches.size()) search.cycle = 0;

        editor.cursor = search.matches[search.cycle];
        editor.clampCursor();

        int line = editor.lineOf(editor.cursor);
        float top = Constants::PAD + Constants::TOP_PADDING +
            (search.open ? Constants::SEARCH_BAR_EXTRA_PADDING : 0.0f);
        float y = top - editor.scroll + line * editor.lineHeight();

        if (y < top) editor.scroll -= top - y;
        if (y > GetScreenHeight() - 120.0f) editor.scroll += y - (GetScreenHeight() - 120.0f);
    }

    if (IsKeyPressed(KEY_ESCAPE))
    {
        search.open = false;
        search.query.clear();
        search.matches.clear();
        search.wordMatches.clear();
        search.lineMatches.clear();
        search.cursor = 0;
        search.cycle = -1;
    }
}

std::vector<std::string> splitLines(const std::string& text)
{
    std::vector<std::string> lines;
    std::string current;

    for (char c : text)
    {
        if (c == '\n')
        {
            lines.push_back(current);
            current.clear();
        }
        else current += c;
    }
    lines.push_back(current);

    return lines;
}
