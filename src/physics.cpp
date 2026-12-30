#include "physics.hpp"
#include "editor.hpp"
#include "raylib.h"
#include <algorithm>

void createWalls(b2WorldId world, b2BodyId& ground, b2BodyId& leftWall,
                 b2BodyId& rightWall, int width, int height)
{
    if (b2Body_IsValid(ground)) b2DestroyBody(ground);
    if (b2Body_IsValid(leftWall)) b2DestroyBody(leftWall);
    if (b2Body_IsValid(rightWall)) b2DestroyBody(rightWall);

    b2BodyDef bodyDef = b2DefaultBodyDef();
    b2ShapeDef shapeDef = b2DefaultShapeDef();
    shapeDef.material.friction = Constants::GROUND_FRICTION;
    shapeDef.material.restitution = Constants::GROUND_RESTITUTION;

    bodyDef.position = { width / 2.0f / Constants::SCALE, (height - 30) / Constants::SCALE };
    ground = b2CreateBody(world, &bodyDef);
    b2Polygon groundBox = b2MakeBox(width / 2.0f / Constants::SCALE, Constants::GROUND_HEIGHT / Constants::SCALE);
    b2CreatePolygonShape(ground, &shapeDef, &groundBox);

    b2ShapeDef wallDef = b2DefaultShapeDef();
    wallDef.material.friction = Constants::WALL_FRICTION;
    wallDef.material.restitution = Constants::WALL_RESTITUTION;

    bodyDef.position = { Constants::WALL_THICKNESS / Constants::SCALE, height / 2.0f / Constants::SCALE };
    leftWall = b2CreateBody(world, &bodyDef);
    b2Polygon leftBox = b2MakeBox(Constants::WALL_THICKNESS / Constants::SCALE, height / 2.0f / Constants::SCALE);
    b2CreatePolygonShape(leftWall, &wallDef, &leftBox);

    bodyDef.position = { (width - 1) / Constants::SCALE, height / 2.0f / Constants::SCALE };
    rightWall = b2CreateBody(world, &bodyDef);
    b2Polygon rightBox = b2MakeBox(Constants::WALL_THICKNESS / Constants::SCALE, height / 2.0f / Constants::SCALE);
    b2CreatePolygonShape(rightWall, &wallDef, &rightBox);
}

void dropWord(const std::string& text, float x, float y, const Font& font, Editor& editor,
              b2WorldId world, std::vector<Word>& words)
{
    if (text.empty()) return;

    float width = MeasureTextEx(font, text.c_str(), editor.fontSize, 1.0f).x;
    float halfWidth = std::max(Constants::WORD_MIN_HALF_WIDTH, width / Constants::SCALE / 2.0f);
    float halfHeight = std::max(Constants::WORD_MIN_HALF_WIDTH, editor.fontSize / 2.0f / Constants::SCALE);

    b2BodyDef bodyDef = b2DefaultBodyDef();
    bodyDef.type = b2_dynamicBody;
    bodyDef.position = {(x + width / 2.0f) / Constants::SCALE,
                        (y + editor.fontSize / 2.0f) / Constants::SCALE};
    b2BodyId body = b2CreateBody(world, &bodyDef);

    b2Polygon box = b2MakeBox(halfWidth, halfHeight);
    b2ShapeDef shapeDef = b2DefaultShapeDef();
    shapeDef.density = Constants::WORD_DENSITY;
    shapeDef.material.friction = Constants::WORD_FRICTION;
    shapeDef.material.restitution = Constants::WORD_RESTITUTION;
    b2ShapeId shape = b2CreatePolygonShape(body, &shapeDef, &box);

    words.push_back({ text, body, shape });
}

void clearWords(std::vector<Word>& words)
{
    for (auto& word : words)
        if (b2Body_IsValid(word.body)) b2DestroyBody(word.body);
    words.clear();
}

void applyPhysicsToAllText(Editor& editor, b2WorldId world, std::vector<Word>& words, const Font& font)
{
    // keep the file text so turning physics off doesnt scramble the source
    if (!editor.filePath.empty())
    {
        editor.physicsRestoreSnapshot = {
            editor.text, editor.cursor, editor.selectionAnchor, words.size()
        };
        editor.physicsRestoreScroll = editor.scroll;
        editor.hasPhysicsRestoreSnapshot = true;
    }

    std::vector<std::string> lines = splitLines(editor.text);

    for (int i = 0; i < (int)lines.size(); i++) {
        std::string line = lines[i];
        int pos = 0;
        while (pos < (int)line.size())
        {
            while (pos < (int)line.size() && (line[pos] == ' ' || line[pos] == '\t')) pos++;
            if (pos >= (int)line.size()) break;

            int start = pos;
            while (pos < (int)line.size() && line[pos] != ' ' && line[pos] != '\t') pos++;
            std::string word = line.substr(start, pos - start);
            if (!word.empty())
            {
                std::string before = line.substr(0, start);
                float x = Constants::TEXT_LEFT + MeasureTextEx(font, before.c_str(), editor.fontSize, 1.0f).x;
                float y = Constants::PAD + Constants::TOP_PADDING + i * editor.lineHeight();
                dropWord(word, x, y, font, editor, world, words);
            }
        }
    }
    editor.text.clear();
    editor.cursor = 0;
    editor.selectionAnchor = -1;
    editor.scroll = 0.0f;
    editor.undoHistory.clear();
    editor.redoHistory.clear();
}

void syncWordGeometry(std::vector<Word>& words, const Editor& editor,
                      const Font& font, uint64_t fontGen)
{
    for (Word& word : words)
    {
        if (!b2Body_IsValid(word.body) || !b2Shape_IsValid(word.shape)) continue;
        if (word.cachedWidth >= 0.0f &&
            word.cachedFontSize == editor.fontSize &&
            word.cachedFontGeneration == fontGen)
            continue;

        word.cachedWidth = MeasureTextEx(font, word.text.c_str(), editor.fontSize, 1.0f).x;
        word.cachedFontSize = editor.fontSize;
        word.cachedFontGeneration = fontGen;

        float halfWidth = std::max(Constants::WORD_MIN_HALF_WIDTH,
                                   word.cachedWidth / Constants::SCALE / 2.0f);
        float halfHeight = std::max(Constants::WORD_MIN_HALF_WIDTH,
                                    editor.fontSize / 2.0f / Constants::SCALE);
        b2Polygon box = b2MakeBox(halfWidth, halfHeight);
        b2Shape_SetPolygon(word.shape, &box);
        b2Body_UpdateMassFromShapes(word.body);
    }
}

void convertPhysicsToText(Editor& editor, std::vector<Word>& words)
{
    // a file was opened, put the original text back instead of the fallen words
    if (!editor.filePath.empty() && editor.hasPhysicsRestoreSnapshot)
    {
        clearWords(words);
        editor.text = editor.physicsRestoreSnapshot.text;
        editor.cursor = editor.physicsRestoreSnapshot.cursor;
        editor.selectionAnchor = editor.physicsRestoreSnapshot.selectionAnchor;
        editor.scroll = editor.physicsRestoreScroll;
        editor.hasPhysicsRestoreSnapshot = false;
        editor.undoHistory.clear();
        editor.redoHistory.clear();
        return;
    }

    if (words.empty()) return;

    struct PlacedWord
    {
        float y;
        float x;
        const std::string* text;
    };

    std::vector<PlacedWord> placed;
    placed.reserve(words.size());
    for (auto& word : words)
    {
        if (!b2Body_IsValid(word.body)) continue;
        b2Vec2 pos = b2Body_GetPosition(word.body);
        placed.push_back({ pos.y * Constants::SCALE, pos.x * Constants::SCALE, &word.text });
    }

    std::sort(placed.begin(), placed.end(), [](const PlacedWord& a, const PlacedWord& b)
    {
        if (a.y != b.y) return a.y < b.y;
        return a.x < b.x;
    });

    float lineGap = editor.fontSize * Constants::LINE_BREAK_THRESHOLD_MULTIPLIER;
    std::string result;
    float lastY = 0.0f;
    bool first = true;
    for (const PlacedWord& word : placed)
    {
        if (!first && word.y - lastY > lineGap)
            result += "\n";
        if (!result.empty() && result.back() != '\n')
            result += " ";
        result += *word.text;
        lastY = word.y;
        first = false;
    }

    clearWords(words);
    editor.text = result;
    editor.cursor = (int)editor.text.size();
    editor.selectionAnchor = -1;
    editor.undoHistory.clear();
    editor.redoHistory.clear();
}
