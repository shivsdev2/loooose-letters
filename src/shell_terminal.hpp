#pragma once

#include "raylib.h"
#include <cstddef>
#include <string>
#include <vector>

// basic shell panel for linux, bash in a pty
// no colours or fullscreen apps
struct ShellTerminal
{
    Font font{};
    bool ownsFont = false;

    bool running = false;
    std::string status;
    std::string cwd; // shown in the panel title

    // already wrapped to cols
    std::vector<std::string> lines;
    int cursorRow = 0;
    int cursorCol = 0;
    int viewOffset = 0; // lines scrolled up from bottom

    int masterFd = -1;
    int childPid = -1;
    int rows = 24;
    int cols = 80;

    int parseState = 0;
    std::string csiBuffer;
};

bool shellLoadFont(ShellTerminal& term, const std::string& path);
void shellUnloadFont(ShellTerminal& term);

bool shellStart(ShellTerminal& term);
void shellStop(ShellTerminal& term);

void shellUpdate(ShellTerminal& term);
void shellFeed(ShellTerminal& term, const char* data, std::size_t size);
void shellHandleInput(ShellTerminal& term);
void shellResize(ShellTerminal& term, int rows, int cols);
void shellScroll(ShellTerminal& term, int lines);

void shellLayout(ShellTerminal& term, Rectangle body, int& rows, int& cols);
void shellDraw(ShellTerminal& term, Rectangle body);
