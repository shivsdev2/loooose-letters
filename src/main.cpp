#include "types.hpp"
#include "utils.hpp"
#include "physics.hpp"
#include "editor.hpp"
#include "rendering.hpp"
#include "font_manager.hpp"
#include "shell_terminal.hpp"
#include "file_io.hpp"

#include "raylib.h"
#include "box2d/box2d.h"
#include <algorithm>
#include <cmath>
#include <iostream>

int main(int argc, char* argv[])
{
    if (argc > 2)
    {
        std::cerr << "Usage: LooseLetters [file]\n";
        return 2;
    }

    std::string filePath;
    std::string initialText;
    if (argc == 2)
    {
        filePath = argv[1];
        std::string error;
        if (!openOrCreateFile(filePath, initialText, error))
        {
            std::cerr << "LooseLetters: " << error << '\n';
            return 1;
        }
    }

    SetConfigFlags(FLAG_WINDOW_RESIZABLE | FLAG_WINDOW_HIGHDPI);
    InitWindow(1440, 900, "Loose Letters");
    if (!filePath.empty())
    {
        std::string title = "Loose Letters - " + filePath;
        SetWindowTitle(title.c_str());
    }
    SetWindowMinSize(800, 600);
    SetTargetFPS(60);

    FontManager fontManager;
    fontManager.loadFonts(getExeDir() + "/fonts");
    Font font = fontManager.getCurrentFont();
    if (!IsFontValid(font))
    {
        TraceLog(LOG_ERROR, "Font missing");
        fontManager.unloadFonts();
        CloseWindow();
        return 1;
    }

    Font uiFont = LoadFontEx((getExeDir() + "/fonts/Roboto-Regular.ttf").c_str(), 16, nullptr, 0);
    bool uiFontOwned = IsFontValid(uiFont);
    if (!uiFontOwned) uiFont = font;
    else SetTextureFilter(uiFont.texture, TEXTURE_FILTER_BILINEAR);

    ShellTerminal shell;
    shellLoadFont(shell, getExeDir() + "/fonts/terminal/LiberationMono-Regular.ttf");

    Editor editor;
    editor.filePath = filePath;
    editor.text = initialText;
    editor.cursor = (int)editor.text.size();
    Search search;

    float gravityX = 0;
    float gravityY = 9.8f;

    b2WorldDef worldDef = b2DefaultWorldDef();
    worldDef.gravity = {gravityX, gravityY};
    b2WorldId world = b2CreateWorld(&worldDef);

    b2BodyId ground = b2_nullBodyId;
    b2BodyId leftWall = b2_nullBodyId;
    b2BodyId rightWall = b2_nullBodyId;

    int wallWidth = GetScreenWidth();
    int wallHeight = GetScreenHeight();
    createWalls(world, ground, leftWall, rightWall, wallWidth, wallHeight);

    std::vector<Word> words;
    bool physicsEnabled = true;
    bool physicsPaused = false;
    bool actionMenuOpen = false;
    bool panelOpen = false;

    auto toggleSearch = [&]()
    {
        search.open = !search.open;
        if (!search.open)
        {
            search.query.clear();
            search.matches.clear();
            search.wordMatches.clear();
            search.lineMatches.clear();
            search.cursor = 0;
            search.cycle = -1;
        }
    };

    auto togglePhysics = [&]()
    {
        bool newState = !physicsEnabled;
        if (newState)
            applyPhysicsToAllText(editor, world, words, font);
        else
            convertPhysicsToText(editor, words);
        physicsEnabled = newState;
        physicsPaused = false;
        if (search.open) updateSearch(search, editor, words);
    };

    auto resetPhysics = [&]()
    {
        clearWords(words);
        gravityX = 0.0f;
        gravityY = 9.8f;
        b2World_SetGravity(world, {gravityX, gravityY});
        physicsPaused = false;
    };

    while (!WindowShouldClose())
    {
        float dt = GetFrameTime();
        int screenWidth = GetScreenWidth();
        int screenHeight = GetScreenHeight();
        if (screenWidth != wallWidth || screenHeight != wallHeight)
        {
            createWalls(world, ground, leftWall, rightWall, screenWidth, screenHeight);
            wallWidth = screenWidth;
            wallHeight = screenHeight;
        }

        Vector2 mouse = GetMousePosition();
        Rectangle menuButton{(float)(screenWidth - 54), 18, Constants::MENU_BUTTON_SIZE, Constants::MENU_BUTTON_SIZE};
        float actionMenuWidth = Constants::ACTION_MENU_WIDTH;
        float actionMenuHeight = Constants::ACTION_MENU_HEIGHT;
        float actionMenuX = screenWidth - actionMenuWidth - 20;
        float actionMenuY = 62;
        Rectangle actionMenu{actionMenuX, actionMenuY, actionMenuWidth, actionMenuHeight};

        float panelHeight = std::min(
            Constants::TERMINAL_PANEL_HEIGHT,
            (float)screenHeight - Constants::STATUS_BAR_HEIGHT - 40.0f);
        Rectangle panel{0, screenHeight - Constants::STATUS_BAR_HEIGHT - panelHeight,
                        (float)screenWidth, panelHeight};
        Rectangle panelBody{panel.x, panel.y + 34, panel.width, panel.height - 34};
        bool fontMenuOpened = false;
        bool uiClickConsumed = false;

        if (IsMouseButtonPressed(MOUSE_LEFT_BUTTON)) {
            if (CheckCollisionPointRec(mouse, menuButton))
            {
                actionMenuOpen = !actionMenuOpen;
                uiClickConsumed = true;
            }
            else if (actionMenuOpen && CheckCollisionPointRec(mouse, actionMenu))
            {
                uiClickConsumed = true;
                int item = -1;
                for (int i = 0; i < 5; i++) {
                    Rectangle itemBounds{
                        actionMenu.x + 7,
                        actionMenu.y + 8 + i * Constants::ACTION_MENU_ITEM_HEIGHT,
                        actionMenu.width - 14,
                        36
                    };
                    if (CheckCollisionPointRec(mouse, itemBounds))
                    {
                        item = i;
                        break;
                    }
                }

                if (item == 0) togglePhysics();
                else if (item == 1) toggleSearch();
                else if (item == 2)
                {
                    fontManager.showFontMenu = true;
                    fontMenuOpened = true;
                }
                else if (item == 3 && physicsEnabled)
                    physicsPaused = !physicsPaused;
                else if (item == 4)
                    resetPhysics();
                actionMenuOpen = false;
            }
            else
                actionMenuOpen = false;
        }

        if (IsKeyPressed(KEY_F4)) {
            panelOpen = !panelOpen;
            actionMenuOpen = false;
            if (panelOpen)
            {
                fontManager.showFontMenu = false;
                if (!shell.running) shellStart(shell);
            }
        }

        bool fontMenuWasOpen = fontManager.showFontMenu;
        if (fontManager.showFontMenu && !fontMenuOpened)
            handleFontMenu(fontManager);
        font = fontManager.getCurrentFont();

        bool ctrl = IsKeyDown(KEY_LEFT_CONTROL) || IsKeyDown(KEY_RIGHT_CONTROL);
        bool alt = IsKeyDown(KEY_LEFT_ALT) || IsKeyDown(KEY_RIGHT_ALT);

        if (panelOpen)
            shellHandleInput(shell);
        else if (search.open)
            handleSearch(search, editor, words);
        else
        {
            if (ctrl && alt)
            {
                bool changed = false;

                if (IsKeyPressed(KEY_UP))    { gravityY--; changed = true; }
                if (IsKeyPressed(KEY_DOWN))  { gravityY++; changed = true; }
                if (IsKeyPressed(KEY_LEFT))  { gravityX--; changed = true; }
                if (IsKeyPressed(KEY_RIGHT)) { gravityX++; changed = true; }
                if (IsKeyPressed(KEY_BACKSPACE))
                {
                    gravityX = 0;
                    gravityY = 9.8f;
                    changed = true;
                }

                if (changed)
                {
                    b2World_SetGravity(world, {gravityX, gravityY});
                    // sleeping bodies ignore gravity changes
                    for (auto& word : words)
                        if (b2Body_IsValid(word.body)) b2Body_SetAwake(word.body, true);
                }
            }

            if (!fontMenuWasOpen && !uiClickConsumed)
                handleEditor(editor, search, font, world, words, physicsEnabled);
        }

        if (!editor.filePath.empty() && ctrl && IsKeyPressed(KEY_S))
        {
            // save the text from before physics grabbed it
            std::string error;
            const std::string& contents =
                physicsEnabled && editor.hasPhysicsRestoreSnapshot
                    ? editor.physicsRestoreSnapshot.text : editor.text;
            if (!saveFile(editor.filePath, contents, error))
                TraceLog(LOG_ERROR, "%s", error.c_str());
        }

        if (!panelOpen && ctrl && IsKeyPressed(KEY_F))
            toggleSearch();

        if (!panelOpen && ctrl && IsKeyPressed(KEY_P))
            togglePhysics();
        if (!panelOpen && ctrl && IsKeyPressed(KEY_SPACE) && physicsEnabled)
            physicsPaused = !physicsPaused;

        syncWordGeometry(words, editor, font, fontManager.generation);

        float wheel = GetMouseWheelMove();
        if (!fontManager.showFontMenu && !panelOpen)
            editor.scroll -= wheel * 35;
        else if (panelOpen && CheckCollisionPointRec(mouse, panelBody))
            shellScroll(shell, (int)(wheel * 3.0f));
        if (editor.scroll < 0) editor.scroll = 0;

        int lineCount = (int)std::count(editor.text.begin(), editor.text.end(), '\n') + 1;
        float contentHeight = lineCount * editor.lineHeight();
        float topPad = Constants::PAD + (search.open ? Constants::SEARCH_BAR_EXTRA_PADDING * 2.0f : Constants::TOP_PADDING);
        float usableHeight = GetScreenHeight() - Constants::STATUS_BAR_HEIGHT - topPad;
        float maxScroll = std::max(0.0f, contentHeight - usableHeight);
        if (editor.scroll > maxScroll) editor.scroll = maxScroll;

        if (panelOpen) {
            int shellRows = 24;
            int shellCols = 80;
            shellLayout(shell, panelBody, shellRows, shellCols);
            shellResize(shell, shellRows, shellCols);
        }
        // keep reading even when hidden or the pty buffer fills up
        shellUpdate(shell);

        float physicsDt = std::min(dt, 1.0f / 30.0f);
        if (physicsEnabled && !physicsPaused && physicsDt > 0.0f &&
            b2World_GetAwakeBodyCount(world) > 0)
            b2World_Step(world, physicsDt, Constants::PHYSICS_SUB_STEPS);

        BeginDrawing();
        ClearBackground(Color{19, 20, 24, 255});

        DrawTextEx(font, "LOOSE LETTERS", {Constants::PAD, 18}, 20, 1,
                   Color{165, 172, 185, 255});

        Color menuButtonColor = actionMenuOpen
            ? Color{48, 52, 62, 255} : Color{35, 38, 46, 255};
        DrawRectangleRounded(menuButton, 0.2f, 6, menuButtonColor);
        float menuCenterX = menuButton.x + menuButton.width / 2;
        float menuCenterY = menuButton.y + menuButton.height / 2;
        for (int i = -1; i <= 1; i++)
            DrawCircle((int)(menuCenterX + i * 7), (int)menuCenterY, 2.5f,
                       Color{220, 224, 232, 255});

        if (search.open) drawSearch(search, font, screenWidth);

        float lineY = search.open ? 110 : 70;
        DrawLine(30, lineY, screenWidth - 30, lineY, Color{45, 47, 54, 255});

        drawEditor(editor, search, font, screenHeight, !panelOpen);
        drawWords(words, search, editor, font, fontManager.generation);

        if (actionMenuOpen)
        {
            DrawRectangleRounded(actionMenu, 0.12f, 8, Color{30, 33, 40, 255});
            DrawRectangleRoundedLinesEx(actionMenu, 0.12f, 8, 1, Color{67, 72, 83, 255});

            const char* labels[] = {
                physicsEnabled ? "Physics: On" : "Physics: Off",
                "Search",
                "Select font",
                !physicsEnabled ? "Physics disabled"
                                : (physicsPaused ? "Resume physics" : "Pause physics"),
                "Reset physics"
            };
            for (int i = 0; i < 5; i++)
            {
                Rectangle itemBounds{
                    actionMenu.x + 7,
                    actionMenu.y + 8 + i * Constants::ACTION_MENU_ITEM_HEIGHT,
                    actionMenu.width - 14,
                    36
                };
                bool disabled = i == 3 && !physicsEnabled;
                bool hovered = !disabled && CheckCollisionPointRec(mouse, itemBounds);
                Color itemColor = hovered ? Color{48, 53, 64, 255} : Color{34, 37, 45, 255};
                DrawRectangleRounded(itemBounds, 0.2f, 6, itemColor);
                DrawTextEx(font, labels[i],
                           {itemBounds.x + 14, itemBounds.y + 8}, 18, 1,
                           disabled ? Color{112, 116, 124, 255} : Color{220, 224, 232, 255});
            }
        }

        drawFontMenu(fontManager, font, screenWidth, screenHeight);

        if (panelOpen)
        {
            DrawRectangleRec(panel, Color{18, 20, 25, 255});
            DrawLine(0, (int)panel.y, screenWidth, (int)panel.y, Color{70, 76, 88, 255});

            std::string title = shell.cwd.empty() ? std::string("SHELL") : shell.cwd;
            const char* titleText = title.c_str();
            float maxTitleWidth = screenWidth - 140.0f;
            float titleWidth = MeasureTextEx(shell.font, titleText, 16, 0).x;
            while (titleWidth > maxTitleWidth && titleText[0] != '\0')
            {
                titleText++;
                titleWidth = MeasureTextEx(shell.font, titleText, 16, 0).x;
            }
            DrawTextEx(shell.font, titleText, {Constants::PAD, panel.y + 8}, 16, 0,
                       Color{200, 206, 216, 255});

            const char* panelHint = "F4 close";
            Vector2 panelHintSize = MeasureTextEx(shell.font, panelHint, 14, 0);
            DrawTextEx(shell.font, panelHint,
                       {screenWidth - Constants::PAD - panelHintSize.x, panel.y + 9},
                       14, 0, Color{140, 146, 156, 255});

            shellDraw(shell, panelBody);
        }

        DrawRectangle(0, screenHeight - Constants::STATUS_BAR_HEIGHT, screenWidth, Constants::STATUS_BAR_HEIGHT, Color{25, 27, 32, 255});
        DrawLine(0, screenHeight - Constants::STATUS_BAR_HEIGHT, screenWidth, screenHeight - Constants::STATUS_BAR_HEIGHT,
                 Color{55, 59, 68, 255});

        int totalWords = countWords(editor, words);
        const char* physicsStatus = !physicsEnabled ? "OFF" : physicsPaused ? "PAUSED" : "ON";
        const char* status = TextFormat("PHYSICS %s   WORDS %d", physicsStatus, totalWords);
        Vector2 statusSize = MeasureTextEx(uiFont, status, 16, 0);
        const char* hint = "F4 terminal   Ctrl+Z/Y undo/redo   Ctrl+A all   Ctrl+C/X/V";
        DrawTextEx(uiFont, hint, {Constants::PAD, (float)(screenHeight - 30)}, 16, 0,
                   Color{168, 173, 183, 255});
        DrawTextEx(uiFont, status,
                   {screenWidth - Constants::PAD - statusSize.x, (float)(screenHeight - 30)},
                   16, 0, Color{180, 186, 196, 255});

        EndDrawing();
    }

    clearWords(words);

    if (b2Body_IsValid(ground)) b2DestroyBody(ground);
    if (b2Body_IsValid(leftWall)) b2DestroyBody(leftWall);
    if (b2Body_IsValid(rightWall)) b2DestroyBody(rightWall);

    b2DestroyWorld(world);
    if (!editor.filePath.empty())
    {
        std::string error;
        const std::string& contents =
            physicsEnabled && editor.hasPhysicsRestoreSnapshot
                ? editor.physicsRestoreSnapshot.text : editor.text;
        if (!saveFile(editor.filePath, contents, error))
            TraceLog(LOG_ERROR, "%s", error.c_str());
    }
    shellStop(shell);
    shellUnloadFont(shell);
    if (uiFontOwned) UnloadFont(uiFont);
    fontManager.unloadFonts();
    CloseWindow();
    return 0;
}