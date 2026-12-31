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
#define GLFW_INCLUDE_NONE
#include <GLFW/glfw3.h>
#include <algorithm>
#include <cmath>
#include <filesystem>
#include <iostream>

namespace
{
const float STATUS_SECONDS = 4.0f;
const float ERROR_SECONDS = 7.0f;
const float PICKER_RECENT_TOP = 154.0f;
const float PICKER_RECENT_ROW = 28.0f;
const float PICKER_ENTRY_TOP = 292.0f;
const float PICKER_ROW_HEIGHT = 30.0f;
const float PICKER_BUTTON_GAP = 52.0f;

struct App
{
    Editor editor;
    Search search;
    std::vector<Word> words;
    FontManager fontManager;
    Font font{};
    Font uiFontSmall{};
    Font uiFont{};
    Font uiFontBig{};
    ShellTerminal shell;

    b2WorldId world{};
    b2BodyId ground = b2_nullBodyId;
    b2BodyId leftWall = b2_nullBodyId;
    b2BodyId rightWall = b2_nullBodyId;
    int wallWidth = 0;
    int wallHeight = 0;
    float gravityX = 0.0f;
    float gravityY = 9.8f;

    bool physicsEnabled = true;
    bool physicsPaused = false;
    bool actionMenuOpen = false;
    bool panelOpen = false;
    bool appExit = false;

    bool pickerOpen = false;
    bool pickerSaveAs = false;
    bool pickerPathFocused = true;
    bool confirmOpen = false;
    bool closeAfterConfirm = false;
    bool saveAsForConfirm = false;
    std::string pendingOpenPath;
    std::string pickerPath;
    std::string pickerDirectory;
    std::string pickerError;
    std::vector<FileEntry> pickerEntries;
    std::vector<std::string> recentFiles;
    int pickerSelected = -1;
    int pickerScroll = 0;
    bool scrollbarDragging = false;
    float scrollbarGrabOffset = 0.0f;
    std::string statusMessage;
    float statusMessageUntil = 0.0f;

    // when physics is on, the real text is kept in the restore snapshot
    const std::string& docText() const
    {
        if (physicsEnabled && editor.hasPhysicsRestoreSnapshot)
            return editor.physicsRestoreSnapshot.text;
        return editor.text;
    }

    bool dirty() const
    {
        return docText() != editor.savedText;
    }

    void setStatus(const std::string& message, float seconds = STATUS_SECONDS)
    {
        statusMessage = message;
        statusMessageUntil = GetTime() + seconds;
    }

    void refreshFolder()
    {
        pickerEntries = listFolder(pickerDirectory, pickerError);
        pickerSelected = -1;
        pickerScroll = 0;
    }

    Rectangle pickerDialog(int screenWidth, int screenHeight) const
    {
        float width = std::min(780.0f, screenWidth - 40.0f);
        float height = std::min(600.0f, screenHeight - 40.0f);
        return {(screenWidth - width) / 2.0f, (screenHeight - height) / 2.0f, width, height};
    }

    Rectangle confirmDialog(int screenWidth, int screenHeight) const
    {
        float width = std::min(560.0f, screenWidth - 40.0f);
        return {(screenWidth - width) / 2.0f, screenHeight / 2.0f - 130.0f, width, 260.0f};
    }

    Rectangle pickerParentButton(const Rectangle& dialog) const
    {
        return {dialog.x + 22, dialog.y + dialog.height - PICKER_BUTTON_GAP, 96, 38};
    }

    Rectangle pickerAcceptButton(const Rectangle& dialog) const
    {
        return {dialog.x + dialog.width - 124, dialog.y + dialog.height - PICKER_BUTTON_GAP, 102, 38};
    }

    Rectangle pickerCancelButton(const Rectangle& dialog) const
    {
        Rectangle accept = pickerAcceptButton(dialog);
        return {accept.x - 12 - 96, dialog.y + dialog.height - PICKER_BUTTON_GAP, 96, 38};
    }

    void openPicker(bool saveAs)
    {
        pickerOpen = true;
        pickerSaveAs = saveAs;
        pickerPathFocused = true;
        pickerPath = saveAs ? editor.filePath : "";

        if (!editor.filePath.empty())
            pickerDirectory = std::filesystem::path(editor.filePath).parent_path().string();
        if (pickerDirectory.empty())
            pickerDirectory = std::filesystem::current_path().string();

        refreshFolder();
        recentFiles = loadRecentFiles();
        actionMenuOpen = false;
    }

    void goUpFolder()
    {
        std::filesystem::path parent(pickerDirectory);
        if (parent.has_parent_path())
        {
            pickerDirectory = parent.parent_path().string();
            refreshFolder();
        }
    }

    void acceptPath()
    {
        if (pickerSaveAs)
        {
            if (saveCurrent(pickerPath))
            {
                pickerOpen = false;
                if (saveAsForConfirm)
                {
                    saveAsForConfirm = false;
                    finishConfirm();
                }
            }
        }
        else
            requestOpen(pickerPath);
    }

    void acceptEntry()
    {
        if (pickerSelected < 0 || pickerSelected >= (int)pickerEntries.size()) return;
        const FileEntry& entry = pickerEntries[pickerSelected];
        if (entry.directory)
        {
            pickerDirectory = entry.path;
            pickerPath.clear();
            refreshFolder();
        }
        else if (pickerSaveAs)
        {
            pickerPath = entry.path;
            pickerPathFocused = true;
        }
        else
            requestOpen(entry.path);
    }

    bool openFile(const std::string& path)
    {
        std::error_code ec;
        std::filesystem::path full = std::filesystem::absolute(path, ec).lexically_normal();
        if (ec)
        {
            setStatus("Could not open " + path, ERROR_SECONDS);
            return false;
        }

        std::string contents;
        std::string error;
        if (!openOrCreateFile(full.string(), contents, error))
        {
            setStatus(error, ERROR_SECONDS);
            return false;
        }

        clearWords(words);
        physicsEnabled = false;
        physicsPaused = false;
        editor.filePath = full.string();
        editor.text = contents;
        editor.savedText = contents;
        editor.cursor = 0;
        editor.selectionAnchor = -1;
        editor.scroll = 0.0f;
        editor.undoHistory.clear();
        editor.redoHistory.clear();
        editor.hasPhysicsRestoreSnapshot = false;
        addRecentFile(editor.filePath, error);
        recentFiles = loadRecentFiles();
        setStatus("Opened " + editor.filePath);
        SetWindowTitle(("Loose Letters - " + editor.filePath).c_str());
        if (search.open) updateSearch(search, editor, words);
        return true;
    }

    bool saveCurrent(const std::string& target = "")
    {
        std::string path = target.empty() ? editor.filePath : target;
        if (path.empty())
        {
            saveAsForConfirm = confirmOpen;
            openPicker(true);
            return false;
        }

        std::filesystem::path savePath(path);
        if (savePath.is_relative())
            savePath = std::filesystem::path(pickerDirectory) / savePath;
        std::error_code ec;
        savePath = std::filesystem::absolute(savePath, ec).lexically_normal();
        if (ec)
        {
            setStatus("Could not save " + path, ERROR_SECONDS);
            return false;
        }
        path = savePath.string();

        std::string error;
        const std::string& contents = docText();
        if (!saveFile(path, contents, error))
        {
            setStatus(error, ERROR_SECONDS);
            return false;
        }

        editor.filePath = path;
        editor.savedText = contents;
        addRecentFile(path, error);
        recentFiles = loadRecentFiles();
        setStatus("Saved " + path);
        SetWindowTitle(("Loose Letters - " + path).c_str());
        return true;
    }

    void finishConfirm()
    {
        confirmOpen = false;
        if (closeAfterConfirm)
            appExit = true;
        else if (!pendingOpenPath.empty())
        {
            std::string path = pendingOpenPath;
            pendingOpenPath.clear();
            openFile(path);
        }
        closeAfterConfirm = false;
    }

    void requestOpen(const std::string& path)
    {
        pickerOpen = false;
        if (path == editor.filePath) return;
        if (dirty())
        {
            pendingOpenPath = path;
            closeAfterConfirm = false;
            confirmOpen = true;
        }
        else
            openFile(path);
    }

    void toggleSearch()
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
    }

    void togglePhysics()
    {
        bool newState = !physicsEnabled;
        if (newState)
            applyPhysicsToAllText(editor, world, words, font);
        else
            convertPhysicsToText(editor, words);
        physicsEnabled = newState;
        physicsPaused = false;
        if (search.open) updateSearch(search, editor, words);
    }

    void resetPhysics()
    {
        clearWords(words);
        gravityX = 0.0f;
        gravityY = 9.8f;
        b2World_SetGravity(world, {gravityX, gravityY});
        physicsPaused = false;
    }

    void handlePickerKeys(bool ctrl, int screenHeight)
    {
        if (IsKeyPressed(KEY_ESCAPE))
        {
            pickerOpen = false;
            saveAsForConfirm = false;
        }
        else if (IsKeyPressed(KEY_UP))
        {
            pickerPathFocused = false;
            if (!pickerEntries.empty())
                pickerSelected = pickerSelected <= 0
                    ? (int)pickerEntries.size() - 1 : pickerSelected - 1;
        }
        else if (IsKeyPressed(KEY_DOWN))
        {
            pickerPathFocused = false;
            if (!pickerEntries.empty())
                pickerSelected = (pickerSelected + 1) % (int)pickerEntries.size();
        }
        else if (IsKeyPressed(KEY_BACKSPACE) && pickerPathFocused)
        {
            if (!pickerPath.empty()) pickerPath.pop_back();
        }
        else if (IsKeyPressed(KEY_BACKSPACE))
            goUpFolder();
        else if (ctrl && IsKeyPressed(KEY_A))
            pickerPath.clear();
        else if (ctrl && IsKeyPressed(KEY_V))
        {
            const char* clipboard = GetClipboardText();
            if (clipboard)
                for (const char* c = clipboard; *c; c++)
                    if (*c >= 32 && *c <= 126) pickerPath.push_back(*c);
        }
        else if (IsKeyPressed(KEY_ENTER))
        {
            if (pickerPathFocused && !pickerPath.empty())
                acceptPath();
            else
                acceptEntry();
        }

        int character = GetCharPressed();
        while (character > 0)
        {
            if (pickerPathFocused && character >= 32 && character <= 126)
                pickerPath.push_back((char)character);
            character = GetCharPressed();
        }

        if (pickerSelected >= 0)
        {
            float height = std::min(600.0f, screenHeight - 40.0f);
            float entriesTop = (screenHeight - height) / 2.0f + PICKER_ENTRY_TOP;
            int visibleEntries = std::max(1, (int)(((screenHeight - height) / 2.0f +
                height - PICKER_BUTTON_GAP - entriesTop) / PICKER_ROW_HEIGHT));
            if (pickerSelected < pickerScroll)
                pickerScroll = pickerSelected;
            else if (pickerSelected >= pickerScroll + visibleEntries)
                pickerScroll = pickerSelected - visibleEntries + 1;
        }
    }

    void handlePickerClick(Vector2 mouse, int screenWidth, int screenHeight)
    {
        Rectangle dialog = pickerDialog(screenWidth, screenHeight);
        Rectangle pathBox{dialog.x + 22, dialog.y + 78, dialog.width - 44, 40};
        Rectangle parentButton = pickerParentButton(dialog);
        Rectangle cancelButton = pickerCancelButton(dialog);
        Rectangle acceptButton = pickerAcceptButton(dialog);

        if (CheckCollisionPointRec(mouse, pathBox))
            pickerPathFocused = true;
        else if (CheckCollisionPointRec(mouse, parentButton))
            goUpFolder();
        else if (CheckCollisionPointRec(mouse, cancelButton))
        {
            pickerOpen = false;
            saveAsForConfirm = false;
        }
        else if (CheckCollisionPointRec(mouse, acceptButton))
        {
            if (!pickerPath.empty()) acceptPath();
            else acceptEntry();
        }
        else
        {
            int recentCount = std::min(3, (int)recentFiles.size());
            for (int i = 0; i < recentCount; i++)
            {
                Rectangle row{dialog.x + 22, dialog.y + PICKER_RECENT_TOP + i * PICKER_RECENT_ROW,
                              dialog.width - 44, 26};
                if (!CheckCollisionPointRec(mouse, row)) continue;
                if (pickerSaveAs)
                    pickerPath = recentFiles[i];
                else
                    requestOpen(recentFiles[i]);
                return;
            }

            float entriesTop = dialog.y + PICKER_ENTRY_TOP;
            float rowHeight = PICKER_ROW_HEIGHT;
            int visibleEntries = std::max(0, (int)((dialog.y + dialog.height - PICKER_BUTTON_GAP -
                                                    entriesTop) / rowHeight));
            for (int row = 0; row < visibleEntries; row++)
            {
                int index = pickerScroll + row;
                if (index >= (int)pickerEntries.size()) break;
                Rectangle bounds{dialog.x + 22, entriesTop + row * rowHeight,
                                 dialog.width - 44, rowHeight};
                if (!CheckCollisionPointRec(mouse, bounds)) continue;
                pickerSelected = index;
                pickerPathFocused = false;
                if (pickerEntries[index].directory)
                {
                    pickerDirectory = pickerEntries[index].path;
                    refreshFolder();
                }
                else
                    pickerPath = pickerEntries[index].path;
                return;
            }
        }
    }

    void handleConfirmClick(Vector2 mouse, int screenWidth)
    {
        Rectangle dialog = confirmDialog(screenWidth, GetScreenHeight());
        Rectangle saveButton{dialog.x + 24, dialog.y + 180, 110, 42};
        Rectangle discardButton{dialog.x + 150, dialog.y + 180, 150, 42};
        Rectangle cancelButton{dialog.x + dialog.width - 24 - 120, dialog.y + 180, 120, 42};

        if (CheckCollisionPointRec(mouse, saveButton))
        {
            if (saveCurrent()) finishConfirm();
        }
        else if (CheckCollisionPointRec(mouse, discardButton))
            finishConfirm();
        else if (CheckCollisionPointRec(mouse, cancelButton))
        {
            confirmOpen = false;
            closeAfterConfirm = false;
            pendingOpenPath.clear();
        }
    }

    void drawDialogButton(Rectangle r, const char* label, Vector2 mouse, float textY)
    {
        bool hovered = CheckCollisionPointRec(mouse, r);
        DrawRectangleRounded(r, 0.15f, 4,
                             hovered ? Color{57, 65, 80, 255}
                                     : Color{43, 47, 56, 255});
        Vector2 size = MeasureTextEx(uiFont, label, Constants::UI_FONT_SIZE, 0);
        DrawTextEx(uiFont, label,
                   {r.x + (r.width - size.x) / 2.0f, r.y + textY},
                   Constants::UI_FONT_SIZE, 0, Color{225, 230, 240, 255});
    }

    int run(const std::string& filePath, const std::string& initialText)
    {
        SetConfigFlags(FLAG_WINDOW_RESIZABLE | FLAG_WINDOW_HIGHDPI);
        InitWindow(1440, 900, "Loose Letters");
        if (!filePath.empty())
            SetWindowTitle(("Loose Letters - " + filePath).c_str());
        SetWindowMinSize(800, 600);
        SetTargetFPS(60);

        fontManager.loadFonts(getExeDir() + "/fonts");
        font = fontManager.getCurrentFont();
        if (!IsFontValid(font))
        {
            TraceLog(LOG_ERROR, "Font missing");
            fontManager.unloadFonts();
            CloseWindow();
            return 1;
        }

        std::string uiPath = getExeDir() + "/fonts/Roboto-Regular.ttf";
        uiFontSmall = LoadFontEx(uiPath.c_str(), Constants::UI_FONT_SMALL_SIZE, nullptr, 0);
        uiFont = LoadFontEx(uiPath.c_str(), Constants::UI_FONT_SIZE, nullptr, 0);
        uiFontBig = LoadFontEx(uiPath.c_str(), Constants::UI_FONT_BIG_SIZE, nullptr, 0);
        bool smallOwned = IsFontValid(uiFontSmall);
        bool normalOwned = IsFontValid(uiFont);
        bool bigOwned = IsFontValid(uiFontBig);
        if (!smallOwned) uiFontSmall = font;
        else SetTextureFilter(uiFontSmall.texture, TEXTURE_FILTER_BILINEAR);
        if (!normalOwned) uiFont = font;
        else SetTextureFilter(uiFont.texture, TEXTURE_FILTER_BILINEAR);
        if (!bigOwned) uiFontBig = font;
        else SetTextureFilter(uiFontBig.texture, TEXTURE_FILTER_BILINEAR);

        shellLoadFont(shell, getExeDir() + "/fonts/terminal/LiberationMono-Regular.ttf");

        editor.filePath = filePath;
        editor.text = initialText;
        editor.savedText = initialText;
        editor.cursor = 0;

        b2WorldDef worldDef = b2DefaultWorldDef();
        worldDef.gravity = {gravityX, gravityY};
        world = b2CreateWorld(&worldDef);
        wallWidth = GetScreenWidth();
        wallHeight = GetScreenHeight();
        createWalls(world, ground, leftWall, rightWall, wallWidth, wallHeight);

        physicsEnabled = filePath.empty();
        recentFiles = loadRecentFiles();
        if (!filePath.empty())
        {
            std::string error;
            addRecentFile(filePath, error);
            recentFiles = loadRecentFiles();
        }
        SetExitKey(KEY_NULL);

        while (!appExit)
        {
            if (WindowShouldClose())
            {
                glfwSetWindowShouldClose(static_cast<GLFWwindow*>(GetWindowHandle()), GLFW_FALSE);
                if (dirty())
                {
                    pickerOpen = false;
                    saveAsForConfirm = false;
                    actionMenuOpen = false;
                    closeAfterConfirm = true;
                    pendingOpenPath.clear();
                    confirmOpen = true;
                }
                else
                    appExit = true;
            }
            if (appExit) break;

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

            if (!pickerOpen && !confirmOpen && IsMouseButtonPressed(MOUSE_LEFT_BUTTON)) {
                if (CheckCollisionPointRec(mouse, menuButton))
                {
                    actionMenuOpen = !actionMenuOpen;
                    uiClickConsumed = true;
                }
                else if (actionMenuOpen && CheckCollisionPointRec(mouse, actionMenu))
                {
                    uiClickConsumed = true;
                    int item = -1;
                    for (int i = 0; i < 6; i++) {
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

                    if (item == 0) openPicker(false);
                    else if (item == 1) togglePhysics();
                    else if (item == 2) toggleSearch();
                    else if (item == 3)
                    {
                        fontManager.showFontMenu = true;
                        fontMenuOpened = true;
                    }
                    else if (item == 4 && physicsEnabled)
                        physicsPaused = !physicsPaused;
                    else if (item == 5)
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
            if (!pickerOpen && !confirmOpen && fontManager.showFontMenu && !fontMenuOpened)
                handleFontMenu(fontManager);
            font = fontManager.getCurrentFont();

            bool ctrl = IsKeyDown(KEY_LEFT_CONTROL) || IsKeyDown(KEY_RIGHT_CONTROL);
            bool alt = IsKeyDown(KEY_LEFT_ALT) || IsKeyDown(KEY_RIGHT_ALT);

            if (pickerOpen)
                handlePickerKeys(ctrl, screenHeight);
            else if (confirmOpen)
            {
                if (IsKeyPressed(KEY_ESCAPE))
                {
                    confirmOpen = false;
                    closeAfterConfirm = false;
                    pendingOpenPath.clear();
                }
                else if (ctrl && IsKeyPressed(KEY_S))
                {
                    if (saveCurrent()) finishConfirm();
                }
                else if (IsKeyPressed(KEY_D))
                    finishConfirm();
            }
            else if (!panelOpen && !search.open && IsKeyPressed(KEY_ESCAPE))
            {
                actionMenuOpen = false;
                if (dirty())
                {
                    closeAfterConfirm = true;
                    pendingOpenPath.clear();
                    confirmOpen = true;
                }
                else
                    appExit = true;
            }
            else if (panelOpen)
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

            if (!pickerOpen && !confirmOpen && !panelOpen && ctrl &&
                IsKeyPressed(KEY_O))
                openPicker(false);
            if (!pickerOpen && !confirmOpen && !panelOpen && ctrl &&
                (IsKeyDown(KEY_LEFT_SHIFT) || IsKeyDown(KEY_RIGHT_SHIFT)) &&
                IsKeyPressed(KEY_S))
                openPicker(true);

            if (!pickerOpen && !confirmOpen && !panelOpen && ctrl &&
                IsKeyPressed(KEY_S))
            {
                saveCurrent();
            }

            if (!pickerOpen && !confirmOpen && !panelOpen && ctrl && IsKeyPressed(KEY_F))
                toggleSearch();

            if (!pickerOpen && !confirmOpen && !panelOpen && ctrl && IsKeyPressed(KEY_P))
                togglePhysics();
            if (!pickerOpen && !confirmOpen && !panelOpen && ctrl &&
                IsKeyPressed(KEY_SPACE) && physicsEnabled)
                physicsPaused = !physicsPaused;

            if (pickerOpen && IsMouseButtonPressed(MOUSE_LEFT_BUTTON))
                handlePickerClick(mouse, screenWidth, screenHeight);
            else if (confirmOpen && !pickerOpen && IsMouseButtonPressed(MOUSE_LEFT_BUTTON))
                handleConfirmClick(mouse, screenWidth);

            syncWordGeometry(words, editor, font, fontManager.generation);

            float wheel = GetMouseWheelMove();
            if (pickerOpen)
            {
                pickerScroll = std::clamp(pickerScroll - (int)wheel,
                                          0, std::max(0, (int)pickerEntries.size() - 1));
            }
            else if (!confirmOpen && !fontManager.showFontMenu && !panelOpen)
                editor.scroll -= wheel * 35;
            else if (panelOpen && CheckCollisionPointRec(mouse, panelBody))
                shellScroll(shell, (int)(wheel * 3.0f));
            if (editor.scroll < 0) editor.scroll = 0;

            float maxScroll = maxEditorScroll(editor, screenHeight, search.open);

            if (!pickerOpen && !confirmOpen && !fontManager.showFontMenu && !panelOpen)
            {
                Rectangle track = editorScrollbarTrack(screenWidth, screenHeight, search.open);
                Rectangle thumb = editorScrollbarThumb(editor, screenWidth, screenHeight, search.open);
                if (maxScroll > 0.0f && IsMouseButtonPressed(MOUSE_LEFT_BUTTON) &&
                    CheckCollisionPointRec(mouse, track))
                {
                    // grab the thumb, or jump to the clicked spot on the track
                    scrollbarDragging = true;
                    scrollbarGrabOffset = CheckCollisionPointRec(mouse, thumb)
                        ? mouse.y - thumb.y : thumb.height / 2.0f;
                }

                if (scrollbarDragging)
                {
                    if (IsMouseButtonDown(MOUSE_LEFT_BUTTON))
                    {
                        float travel = std::max(1.0f, track.height - thumb.height);
                        float t = std::clamp((mouse.y - scrollbarGrabOffset - track.y) / travel,
                                             0.0f, 1.0f);
                        editor.scroll = t * maxScroll;
                    }
                    else scrollbarDragging = false;
                }
            }
            else scrollbarDragging = false;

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

            std::string windowHeading = editor.filePath.empty()
                ? "LOOSE LETTERS" : "LOOSE LETTERS - " +
                  std::filesystem::path(editor.filePath).filename().string();
            if (dirty()) windowHeading += " *";
            DrawTextEx(uiFontBig, windowHeading.c_str(), {Constants::PAD, 14},
                       Constants::UI_FONT_BIG_SIZE, 0, Color{175, 182, 196, 255});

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
                    "Open file...",
                    physicsEnabled ? "Physics: On" : "Physics: Off",
                    "Search",
                    "Select font",
                    !physicsEnabled ? "Physics disabled"
                                    : (physicsPaused ? "Resume physics" : "Pause physics"),
                    "Reset physics"
                };
                for (int i = 0; i < 6; i++)
                {
                    Rectangle itemBounds{
                        actionMenu.x + 7,
                        actionMenu.y + 8 + i * Constants::ACTION_MENU_ITEM_HEIGHT,
                        actionMenu.width - 14,
                        36
                    };
                    bool disabled = i == 4 && !physicsEnabled;
                    bool hovered = !disabled && CheckCollisionPointRec(mouse, itemBounds);
                    Color itemColor = hovered ? Color{48, 53, 64, 255} : Color{34, 37, 45, 255};
                    DrawRectangleRounded(itemBounds, 0.2f, 6, itemColor);
                    DrawTextEx(uiFont, labels[i],
                               {itemBounds.x + 14, itemBounds.y + 7}, Constants::UI_FONT_SIZE, 0,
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
                float maxTitleWidth = screenWidth - 160.0f;
                float titleWidth = MeasureTextEx(uiFontSmall, titleText, Constants::UI_FONT_SMALL_SIZE, 0).x;
                while (titleWidth > maxTitleWidth && titleText[0] != '\0')
                {
                    titleText++;
                    titleWidth = MeasureTextEx(uiFontSmall, titleText, Constants::UI_FONT_SMALL_SIZE, 0).x;
                }
                DrawTextEx(uiFontSmall, titleText, {Constants::PAD, panel.y + 7},
                           Constants::UI_FONT_SMALL_SIZE, 0, Color{200, 206, 216, 255});

                const char* panelHint = "F4 close";
                Vector2 panelHintSize = MeasureTextEx(uiFontSmall, panelHint, Constants::UI_FONT_SMALL_SIZE, 0);
                DrawTextEx(uiFontSmall, panelHint,
                           {screenWidth - Constants::PAD - panelHintSize.x, panel.y + 7},
                           Constants::UI_FONT_SMALL_SIZE, 0, Color{140, 146, 156, 255});

                shellDraw(shell, panelBody);
            }

            DrawRectangle(0, screenHeight - Constants::STATUS_BAR_HEIGHT, screenWidth, Constants::STATUS_BAR_HEIGHT, Color{25, 27, 32, 255});
            DrawLine(0, screenHeight - Constants::STATUS_BAR_HEIGHT, screenWidth, screenHeight - Constants::STATUS_BAR_HEIGHT,
                     Color{55, 59, 68, 255});

            int totalWords = countWords(editor, words);
            const char* physicsStatus = !physicsEnabled ? "OFF" : physicsPaused ? "PAUSED" : "ON";
            const char* status = TextFormat("PHYSICS %s   WORDS %d", physicsStatus, totalWords);
            Vector2 statusSize = MeasureTextEx(uiFont, status, Constants::UI_FONT_SIZE, 0);
            std::string saveStatus;
            Color saveStatusColor{168, 173, 183, 255};
            if (GetTime() < statusMessageUntil && !statusMessage.empty())
            {
                saveStatus = statusMessage;
                saveStatusColor = statusMessage.find("Could not") != std::string::npos
                    ? Color{245, 145, 135, 255} : Color{150, 200, 150, 255};
            }
            else
            {
                saveStatus = dirty() ? "Unsaved changes" : "All changes saved";
                saveStatusColor = dirty()
                    ? Color{235, 190, 110, 255} : Color{150, 200, 150, 255};
            }
            DrawTextEx(uiFont, saveStatus.c_str(),
                       {Constants::PAD, (float)(screenHeight - 33)}, Constants::UI_FONT_SIZE, 0, saveStatusColor);
            DrawTextEx(uiFont, status,
                       {screenWidth - Constants::PAD - statusSize.x, (float)(screenHeight - 33)},
                       Constants::UI_FONT_SIZE, 0, Color{180, 186, 196, 255});

            if (pickerOpen)
            {
                DrawRectangle(0, 0, screenWidth, screenHeight, Color{0, 0, 0, 150});
                Rectangle dialog = pickerDialog(screenWidth, screenHeight);
                DrawRectangleRounded(dialog, 0.08f, 8, Color{30, 33, 40, 255});
                DrawRectangleRoundedLinesEx(dialog, 0.08f, 8, 1, Color{72, 78, 91, 255});
                const char* title = pickerSaveAs ? "SAVE FILE AS" : "OPEN FILE";
                DrawTextEx(uiFontBig, title, {dialog.x + 22, dialog.y + 14},
                           Constants::UI_FONT_BIG_SIZE, 0, Color{225, 230, 240, 255});
                DrawTextEx(uiFontSmall, pickerSaveAs ? "Path (type a new file name or choose one below)"
                                                     : "Path (type or paste a file path)",
                           {dialog.x + 22, dialog.y + 50}, Constants::UI_FONT_SMALL_SIZE, 0,
                           Color{150, 158, 172, 255});

                Rectangle pathBox{dialog.x + 22, dialog.y + 78, dialog.width - 44, 40};
                DrawRectangleRounded(pathBox, 0.12f, 4,
                                     pickerPathFocused ? Color{40, 48, 62, 255}
                                                       : Color{23, 26, 32, 255});
                DrawRectangleRoundedLinesEx(pathBox, 0.12f, 4, 1,
                                            pickerPathFocused ? Color{105, 145, 205, 255}
                                                              : Color{65, 70, 80, 255});
                std::string pathDisplay = pickerPath.empty() ? pickerDirectory : pickerPath;
                DrawTextEx(uiFont, pathDisplay.c_str(),
                           {pathBox.x + 10, pathBox.y + 7}, Constants::UI_FONT_SIZE, 0,
                           Color{225, 230, 240, 255});

                DrawTextEx(uiFontSmall, "RECENT FILES", {dialog.x + 22, dialog.y + 132},
                           Constants::UI_FONT_SMALL_SIZE, 0, Color{150, 158, 172, 255});
                int recentCount = std::min(3, (int)recentFiles.size());
                for (int i = 0; i < recentCount; i++)
                {
                    Rectangle row{dialog.x + 22,
                                  dialog.y + PICKER_RECENT_TOP + i * PICKER_RECENT_ROW,
                                  dialog.width - 44, 26};
                    if (CheckCollisionPointRec(mouse, row))
                        DrawRectangleRounded(row, 0.1f, 4, Color{49, 55, 66, 255});
                    DrawTextEx(uiFontSmall, recentFiles[i].c_str(),
                               {row.x + 8, row.y + 3}, Constants::UI_FONT_SMALL_SIZE, 0,
                               Color{190, 198, 211, 255});
                }

                DrawTextEx(uiFontSmall, pickerDirectory.c_str(),
                           {dialog.x + 22, dialog.y + 238}, Constants::UI_FONT_SMALL_SIZE, 0,
                           Color{175, 190, 215, 255});
                if (!pickerError.empty())
                    DrawTextEx(uiFontSmall, pickerError.c_str(),
                               {dialog.x + 22, dialog.y + 264}, Constants::UI_FONT_SMALL_SIZE, 0,
                               Color{245, 145, 135, 255});
                float entriesTop = dialog.y + PICKER_ENTRY_TOP;
                float rowHeight = PICKER_ROW_HEIGHT;
                int visibleEntries = std::max(0, (int)((dialog.y + dialog.height - PICKER_BUTTON_GAP -
                                                        entriesTop) / rowHeight));
                for (int row = 0; row < visibleEntries; row++)
                {
                    int index = pickerScroll + row;
                    if (index >= (int)pickerEntries.size()) break;
                    Rectangle bounds{dialog.x + 22, entriesTop + row * rowHeight,
                                     dialog.width - 44, rowHeight};
                    bool selected = index == pickerSelected;
                    bool hovered = CheckCollisionPointRec(mouse, bounds);
                    if (selected || hovered)
                        DrawRectangleRounded(bounds, 0.1f, 4,
                                             selected ? Color{54, 91, 145, 255}
                                                      : Color{49, 55, 66, 255});
                    std::string label = pickerEntries[index].directory
                        ? "[DIR] " + pickerEntries[index].name
                        : pickerEntries[index].name;
                    DrawTextEx(uiFont, label.c_str(), {bounds.x + 10, bounds.y + 4},
                               Constants::UI_FONT_SIZE, 0, Color{215, 220, 230, 255});
                }

                drawDialogButton(pickerParentButton(dialog), "Parent", mouse, 7);
                drawDialogButton(pickerCancelButton(dialog), "Cancel", mouse, 7);
                drawDialogButton(pickerAcceptButton(dialog),
                                 pickerSaveAs ? "Save" : "Open", mouse, 7);
            }

            if (confirmOpen && !pickerOpen)
            {
                DrawRectangle(0, 0, screenWidth, screenHeight, Color{0, 0, 0, 150});
                Rectangle dialog = confirmDialog(screenWidth, screenHeight);
                DrawRectangleRounded(dialog, 0.08f, 8, Color{30, 33, 40, 255});
                DrawRectangleRoundedLinesEx(dialog, 0.08f, 8, 1, Color{72, 78, 91, 255});
                DrawTextEx(uiFontBig, "UNSAVED CHANGES", {dialog.x + 24, dialog.y + 18},
                           Constants::UI_FONT_BIG_SIZE, 0, Color{235, 190, 110, 255});
                DrawTextEx(uiFont, "Save your changes before continuing?",
                           {dialog.x + 24, dialog.y + 64}, Constants::UI_FONT_SIZE, 0,
                           Color{215, 220, 230, 255});
                Rectangle saveButton{dialog.x + 24, dialog.y + 180, 110, 42};
                Rectangle discardButton{dialog.x + 150, dialog.y + 180, 150, 42};
                Rectangle cancelButton{dialog.x + dialog.width - 24 - 120, dialog.y + 180, 120, 42};
                drawDialogButton(saveButton, "Save", mouse, 9);
                drawDialogButton(discardButton, "Don't save", mouse, 9);
                drawDialogButton(cancelButton, "Cancel", mouse, 9);
            }

            EndDrawing();
        }

        clearWords(words);

        if (b2Body_IsValid(ground)) b2DestroyBody(ground);
        if (b2Body_IsValid(leftWall)) b2DestroyBody(leftWall);
        if (b2Body_IsValid(rightWall)) b2DestroyBody(rightWall);

        b2DestroyWorld(world);
        shellStop(shell);
        shellUnloadFont(shell);
        if (smallOwned) UnloadFont(uiFontSmall);
        if (normalOwned) UnloadFont(uiFont);
        if (bigOwned) UnloadFont(uiFontBig);
        fontManager.unloadFonts();
        CloseWindow();
        return 0;
    }
};
}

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
        std::error_code ec;
        filePath = std::filesystem::absolute(argv[1], ec).lexically_normal().string();
        if (ec)
        {
            std::cerr << "LooseLetters: bad file path\n";
            return 1;
        }
        std::string error;
        if (!openOrCreateFile(filePath, initialText, error))
        {
            std::cerr << "LooseLetters: " << error << '\n';
            return 1;
        }
    }

    App app;
    return app.run(filePath, initialText);
}
