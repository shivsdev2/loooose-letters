#include "test_framework.hpp"
#include "physics.hpp"

#include "box2d/box2d.h"

namespace
{
b2BodyId createStaticBodyAt(b2WorldId world, float x, float y)
{
    b2BodyDef bodyDef = b2DefaultBodyDef();
    bodyDef.type = b2_staticBody;
    bodyDef.position = { x, y };
    return b2CreateBody(world, &bodyDef);
}
}

TEST_CASE(physicsToTextLines)
{
    b2WorldDef worldDef = b2DefaultWorldDef();
    worldDef.gravity = { 0.0f, 0.0f };
    b2WorldId world = b2CreateWorld(&worldDef);

    // scale 30 -> screen Y is 30, 36, 90, 96
    const b2BodyId first = createStaticBodyAt(world, 1.0f, 1.0f);
    const b2BodyId second = createStaticBodyAt(world, 2.0f, 1.2f);
    const b2BodyId third = createStaticBodyAt(world, 3.0f, 3.0f);
    const b2BodyId fourth = createStaticBodyAt(world, 4.0f, 3.2f);

    std::vector<Word> words = {
        { "fourth", fourth, b2_nullShapeId },
        { "second", second, b2_nullShapeId },
        { "third", third, b2_nullShapeId },
        { "first", first, b2_nullShapeId },
    };

    Editor editor;
    editor.fontSize = 32.0f;
    editor.selectionAnchor = 4;
    editor.undoHistory.push_back({ "old", 3, -1, 0 });
    editor.redoHistory.push_back({ "redo", 3, -1, 0 });

    convertPhysicsToText(editor, words);

    CHECK_EQ(editor.text, std::string("first second\nthird fourth"));
    CHECK_EQ(editor.cursor, static_cast<int>(editor.text.size()));
    CHECK_EQ(editor.selectionAnchor, -1);
    CHECK(editor.undoHistory.empty());
    CHECK(editor.redoHistory.empty());
    CHECK(words.empty());
    CHECK(!b2Body_IsValid(first));
    CHECK(!b2Body_IsValid(second));
    CHECK(!b2Body_IsValid(third));
    CHECK(!b2Body_IsValid(fourth));

    b2DestroyWorld(world);
}

TEST_CASE(physicsToTextOrderX)
{
    b2WorldDef worldDef = b2DefaultWorldDef();
    worldDef.gravity = { 0.0f, 0.0f };
    b2WorldId world = b2CreateWorld(&worldDef);

    const b2BodyId right = createStaticBodyAt(world, 3.0f, 1.0f);
    const b2BodyId left = createStaticBodyAt(world, 1.0f, 1.0f);
    const b2BodyId middle = createStaticBodyAt(world, 2.0f, 1.0f);

    std::vector<Word> words = {
        { "right", right, b2_nullShapeId },
        { "left", left, b2_nullShapeId },
        { "middle", middle, b2_nullShapeId },
    };

    Editor editor;
    editor.fontSize = 32.0f;
    convertPhysicsToText(editor, words);

    CHECK_EQ(editor.text, std::string("left middle right"));
    CHECK(words.empty());

    b2DestroyWorld(world);
}

TEST_CASE(physicsRoundTripPreservesOpenedSource)
{
    b2WorldDef worldDef = b2DefaultWorldDef();
    b2WorldId world = b2CreateWorld(&worldDef);
    const b2BodyId body = createStaticBodyAt(world, 1.0f, 1.0f);
    std::vector<Word> words = {
        { "int", body, b2_nullShapeId },
    };

    Editor editor;
    editor.filePath = "src/main.cpp";
    editor.text.clear();
    editor.physicsRestoreSnapshot = { "int main() {\n    return 0;\n}\n", 12, 4, 1 };
    editor.physicsRestoreScroll = 48.0f;
    editor.hasPhysicsRestoreSnapshot = true;

    convertPhysicsToText(editor, words);

    CHECK_EQ(editor.text, std::string("int main() {\n    return 0;\n}\n"));
    CHECK_EQ(editor.cursor, 12);
    CHECK_EQ(editor.selectionAnchor, 4);
    CHECK_EQ(editor.scroll, 48.0f);
    CHECK(!editor.hasPhysicsRestoreSnapshot);
    CHECK(words.empty());
    CHECK(!b2Body_IsValid(body));
    b2DestroyWorld(world);
}

TEST_CASE(physicsNoWords)
{
    std::vector<Word> words;
    Editor editor;
    editor.text = "keep me";
    editor.cursor = 3;
    editor.selectionAnchor = 1;
    editor.undoHistory.push_back({ "snapshot", 0, -1, 0 });

    convertPhysicsToText(editor, words);

    CHECK_EQ(editor.text, std::string("keep me"));
    CHECK_EQ(editor.cursor, 3);
    CHECK_EQ(editor.selectionAnchor, 1);
    CHECK_EQ(editor.undoHistory.size(), std::size_t(1));
    CHECK(words.empty());
}

TEST_CASE(physicsInvalidBody)
{
    b2WorldDef worldDef = b2DefaultWorldDef();
    worldDef.gravity = { 0.0f, 0.0f };
    b2WorldId world = b2CreateWorld(&worldDef);

    const b2BodyId valid = createStaticBodyAt(world, 1.0f, 1.0f);
    std::vector<Word> words = {
        { "invalid", b2_nullBodyId, b2_nullShapeId },
        { "valid", valid, b2_nullShapeId },
    };

    Editor editor;
    editor.fontSize = 32.0f;
    convertPhysicsToText(editor, words);

    CHECK_EQ(editor.text, std::string("valid"));
    CHECK(words.empty());

    b2DestroyWorld(world);
}

TEST_CASE(applyPhysicsSavesSnapshotForOpenFile)
{
    b2WorldDef worldDef = b2DefaultWorldDef();
    b2WorldId world = b2CreateWorld(&worldDef);

    std::vector<Word> words;
    Editor editor;
    editor.filePath = "notes.txt";
    editor.text = "   "; // only spaces, no text measuring needed
    editor.cursor = 2;
    editor.selectionAnchor = 1;
    editor.scroll = 30.0f;
    Font font{};

    applyPhysicsToAllText(editor, world, words, font);

    CHECK(editor.hasPhysicsRestoreSnapshot);
    CHECK_EQ(editor.physicsRestoreSnapshot.text, std::string("   "));
    CHECK_EQ(editor.physicsRestoreSnapshot.cursor, 2);
    CHECK_EQ(editor.physicsRestoreSnapshot.selectionAnchor, 1);
    CHECK_EQ(editor.physicsRestoreScroll, 30.0f);
    CHECK_EQ(editor.text, std::string(""));
    CHECK_EQ(editor.cursor, 0);
    CHECK_EQ(editor.selectionAnchor, -1);
    CHECK_EQ(editor.scroll, 0.0f);
    CHECK(words.empty());

    b2DestroyWorld(world);
}

TEST_CASE(applyPhysicsSkipsSnapshotWithoutFile)
{
    b2WorldDef worldDef = b2DefaultWorldDef();
    b2WorldId world = b2CreateWorld(&worldDef);

    std::vector<Word> words;
    Editor editor;
    editor.text = "  ";
    editor.cursor = 2;
    Font font{};

    applyPhysicsToAllText(editor, world, words, font);

    CHECK(!editor.hasPhysicsRestoreSnapshot);
    CHECK_EQ(editor.text, std::string(""));
    CHECK_EQ(editor.cursor, 0);
    CHECK(words.empty());

    b2DestroyWorld(world);
}
