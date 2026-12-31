#pragma once

#include "raylib.h"
#include "box2d/box2d.h"
#include <cstdint>
#include <string>
#include <vector>

namespace Constants
{
    constexpr float SCALE = 30.0f;
    constexpr float PAD = 30.0f;
    constexpr float TEXT_LEFT = 86.0f;
    constexpr float LINE_HEIGHT_MULTIPLIER = 1.45f;
    constexpr float WORD_MIN_HALF_WIDTH = 0.2f;
    constexpr float WORD_BOX_HEIGHT = 0.45f;
    constexpr float GROUND_HEIGHT = 0.5f;
    constexpr float WALL_THICKNESS = 0.5f;
    constexpr float WALL_FRICTION = 0.3f, WALL_RESTITUTION = 0.2f;
    constexpr float GROUND_FRICTION = 0.5f, GROUND_RESTITUTION = 0.1f;
    constexpr float WORD_DENSITY = 1.0f;
    constexpr float WORD_FRICTION = 0.5f, WORD_RESTITUTION = 0.1f;
    constexpr float BACKSPACE_INITIAL_DELAY = 0.4f;
    constexpr float BACKSPACE_REPEAT_DELAY = 0.04f;
    constexpr float DELETE_INITIAL_DELAY = 0.4f;
    constexpr float DELETE_REPEAT_DELAY = 0.04f;
    constexpr float ARROW_INITIAL_DELAY = 0.4f;
    constexpr float ARROW_REPEAT_DELAY = 0.05f;
    constexpr float SCROLLBAR_WIDTH = 8.0f;
    constexpr float SCROLLBAR_MARGIN = 8.0f;
    constexpr float SCROLLBAR_MIN_THUMB = 30.0f;
    constexpr float FONT_SIZE_MIN = 10.0f, FONT_SIZE_MAX = 72.0f;
    constexpr float FONT_SIZE_STEP = 2.0f;
    constexpr float FONT_SIZE_DEFAULT = 32.0f;
    constexpr int FONT_LOAD_SIZE = 72;
    constexpr int UI_FONT_SMALL_SIZE = 18;
    constexpr int UI_FONT_SIZE = 22;
    constexpr int UI_FONT_BIG_SIZE = 28;
    constexpr float FONT_MENU_WIDTH = 280.0f, FONT_MENU_HEIGHT = 360.0f;
    constexpr float FONT_MENU_ITEM_HEIGHT = 40.0f;
    constexpr float FONT_MENU_SCROLL_SPEED = 30.0f;
    constexpr float ACTION_MENU_WIDTH = 240.0f, ACTION_MENU_HEIGHT = 256.0f;
    constexpr float ACTION_MENU_ITEM_HEIGHT = 40.0f;
    constexpr float MENU_BUTTON_SIZE = 36.0f;
    constexpr float STATUS_BAR_HEIGHT = 44.0f;
    constexpr float TOP_PADDING = 40.0f;
    constexpr float SEARCH_BAR_EXTRA_PADDING = 40.0f;
    constexpr float LINE_NUMBER_MARGIN = 12.0f;
    constexpr float LINE_NUMBER_FONT_SIZE = 20.0f;
    constexpr float CURSOR_BLINK_RATE = 2.0f;
    constexpr int PHYSICS_SUB_STEPS = 4;
    constexpr float TERMINAL_PANEL_HEIGHT = 300.0f;
    constexpr float SHELL_FONT_SIZE = 19.0f;
    constexpr float SHELL_PADDING = 8.0f;
    constexpr float LINE_BREAK_THRESHOLD_MULTIPLIER = 1.0f;
}

struct TextSnapshot
{
    std::string text;
    int cursor = 0;
    int selectionAnchor = -1;
    std::size_t wordCount = 0;
};

struct Word
{
    std::string text;
    b2BodyId body = b2_nullBodyId;
    b2ShapeId shape = b2_nullShapeId;

    mutable float cachedWidth = -1.0f;
    mutable float cachedFontSize = -1.0f;
    uint64_t cachedFontGeneration = 0;
};

struct Editor
{
    std::string text;
    std::string filePath;
    std::string savedText;
    int cursor = 0;
    int completionSelection = 0;
    int selectionAnchor = -1;
    bool mouseSelecting = false;
    float scroll = 0;
    TextSnapshot physicsRestoreSnapshot;
    float physicsRestoreScroll = 0;
    bool hasPhysicsRestoreSnapshot = false;
    float fontSize = Constants::FONT_SIZE_DEFAULT;
    float backspaceRepeatTimer = 0.0f;
    float deleteRepeatTimer = 0.0f;
    float arrowRepeatTimer = 0.0f;
    std::vector<TextSnapshot> undoHistory;
    std::vector<TextSnapshot> redoHistory;

    float lineHeight() const { return fontSize * Constants::LINE_HEIGHT_MULTIPLIER; }

    int lineStart(int pos) const;
    int lineEnd(int pos) const;
    int lineOf(int pos) const;
    void clampCursor();
    const std::vector<std::string>& lines() const;

    mutable std::string countCacheText;
    mutable size_t countCacheWordCount = 0;
    mutable int countCacheResult = 0;
    mutable bool countCacheValid = false;

private:
    mutable std::vector<std::string> lineCache;
    mutable std::string lineCacheText;
    mutable bool lineCacheValid = false;
};

struct Search
{
    bool open = false;
    std::string query;
    int cursor = 0;
    int cycle = -1;
    std::vector<int> matches;
    std::vector<int> wordMatches;
    std::vector<std::vector<int>> lineMatches;
};

struct FontManager
{
    std::vector<std::string> fontPaths;
    Font currentFont{};
    int currentFontIndex = -1;
    bool ownsFont = false;
    uint64_t generation = 0;
    bool showFontMenu = false;
    float fontMenuScroll = 0;

    void loadFonts(const std::string& fontsDir);
    void selectFont(int index);
    void unloadFonts();
    Font getCurrentFont() const;
};
