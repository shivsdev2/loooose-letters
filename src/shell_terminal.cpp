#include "shell_terminal.hpp"
#include "types.hpp"

#include <algorithm>
#include <cstdio>

#if defined(__linux__)
#include <cerrno>
#include <csignal>
#include <fcntl.h>
#include <pty.h>
#include <sys/ioctl.h>
#include <sys/mman.h>
#include <sys/types.h>
#include <sys/wait.h>
#include <unistd.h>
#endif

namespace
{
constexpr int PARSE_NORMAL = 0, PARSE_ESCAPE = 1, PARSE_CSI = 2, PARSE_STRING = 3;
constexpr int PARSE_STRING_ESC = 4, PARSE_ESCAPE_ONE = 5;
constexpr int MAX_CSI = 64;
constexpr std::size_t SCROLLBACK = 5000;

void ensureRow(ShellTerminal& term)
{
    while ((int)term.lines.size() <= term.cursorRow)
        term.lines.emplace_back();
}

void trimScrollback(ShellTerminal& term)
{
    if (term.lines.size() <= SCROLLBACK) return;

    std::size_t drop = term.lines.size() - SCROLLBACK;
    term.lines.erase(term.lines.begin(), term.lines.begin() + (std::ptrdiff_t)drop);
    term.cursorRow = std::max(0, term.cursorRow - (int)drop);
    term.viewOffset = std::max(0, term.viewOffset - (int)drop);
}

void putChar(ShellTerminal& term, char c)
{
    if (term.cursorCol >= term.cols)
    {
        term.cursorCol = 0;
        term.cursorRow++;
    }

    ensureRow(term);
    std::string& line = term.lines[(std::size_t)term.cursorRow];
    if ((int)line.size() < term.cursorCol)
        line.resize((std::size_t)term.cursorCol, ' ');
    if ((int)line.size() > term.cursorCol)
        line[(std::size_t)term.cursorCol] = c;
    else
        line.push_back(c);
    term.cursorCol++;
}

int paramAt(const std::string& body, int index, int fallback)
{
    int seen = 0;
    int value = 0;
    for (char c : body)
    {
        if (c == ';')
        {
            if (seen == index) return value;
            seen++;
            value = 0;
        }
        else if (c >= '0' && c <= '9')
            value = value * 10 + (c - '0');
    }
    if (seen == index) return value;
    return fallback;
}

void eraseLinePart(ShellTerminal& term, int mode)
{
    ensureRow(term);
    std::string& line = term.lines[(std::size_t)term.cursorRow];
    std::size_t col = (std::size_t)std::max(0, term.cursorCol);

    if (mode == 0)
    {
        if (line.size() > col) line.resize(col);
    }
    else if (mode == 1)
    {
        for (std::size_t i = 0; i < col && i < line.size(); i++)
            line[i] = ' ';
    }
    else
        line.clear();
}

void handleCsi(ShellTerminal& term, const std::string& seq)
{
    if (seq.empty()) return;

    char finalChar = seq.back();
    std::string body = seq.substr(0, seq.size() - 1);
    if (!body.empty() && (body[0] == '?' || body[0] == '>' || body[0] == '!' || body[0] == '='))
        return;

    int first = paramAt(body, 0, 0);
    int second = paramAt(body, 1, 0);
    int count = first > 0 ? first : 1;

    switch (finalChar)
    {
    case 'A':
        term.cursorRow = std::max(0, term.cursorRow - count);
        break;
    case 'B':
        term.cursorRow += count;
        if (term.cursorRow > (int)term.lines.size())
            term.cursorRow = (int)term.lines.size();
        break;
    case 'C':
        term.cursorCol = std::min(term.cols - 1, term.cursorCol + count);
        break;
    case 'D':
        term.cursorCol = std::max(0, term.cursorCol - count);
        break;
    case 'E':
        term.cursorRow = std::min((int)term.lines.size(), term.cursorRow + count);
        term.cursorCol = 0;
        break;
    case 'F':
        term.cursorRow = std::max(0, term.cursorRow - count);
        term.cursorCol = 0;
        break;
    case 'G':
        term.cursorCol = std::max(0, std::min(term.cols - 1, (first > 0 ? first : 1) - 1));
        break;
    case 'H':
    case 'f':
    {
        int top = std::max(0, (int)term.lines.size() - term.rows);
        int row = first > 0 ? first - 1 : 0;
        term.cursorRow = std::min((int)term.lines.size(), top + row);
        term.cursorCol = std::max(0, std::min(term.cols - 1, (second > 0 ? second : 1) - 1));
        break;
    }
    case 'J':
        if (first == 2 || first == 3)
        {
            term.lines.assign(1, std::string());
            term.cursorRow = 0;
            term.cursorCol = 0;
        }
        else if (first == 0)
        {
            eraseLinePart(term, 0);
            term.lines.erase(term.lines.begin() + term.cursorRow + 1, term.lines.end());
        }
        else
        {
            eraseLinePart(term, 1);
            term.lines.erase(term.lines.begin(), term.lines.begin() + term.cursorRow);
            term.cursorRow = 0;
        }
        break;
    case 'K':
        eraseLinePart(term, first);
        break;
    case 'P':
    {
        ensureRow(term);
        std::string& line = term.lines[(std::size_t)term.cursorRow];
        std::size_t col = (std::size_t)std::max(0, term.cursorCol);
        if (col < line.size())
            line.erase(col, std::min(line.size() - col, (std::size_t)count));
        break;
    }
    case 'X':
    {
        ensureRow(term);
        std::string& line = term.lines[(std::size_t)term.cursorRow];
        std::size_t col = (std::size_t)std::max(0, term.cursorCol);
        for (std::size_t i = col; i < line.size() && i < col + (std::size_t)count; i++)
            line[i] = ' ';
        break;
    }
    default:
        break;
    }
}

#if defined(__linux__)
void writeAll(ShellTerminal& term, const std::string& data)
{
    if (term.masterFd < 0 || data.empty()) return;
    const char* cursor = data.data();
    std::size_t left = data.size();
    while (left > 0)
    {
        ssize_t written = write(term.masterFd, cursor, left);
        if (written > 0)
        {
            cursor += written;
            left -= (std::size_t)written;
            continue;
        }
        if (written < 0 && errno == EINTR) continue;
        break; // EAGAIN or child died
    }
}
#else
void writeAll(ShellTerminal&, const std::string&) {}
#endif

void appendUtf8(std::string& out, int codepoint)
{
    if (codepoint < 0x80)
        out += (char)codepoint;
    else if (codepoint < 0x800)
    {
        out += (char)(0xC0 | (codepoint >> 6));
        out += (char)(0x80 | (codepoint & 0x3F));
    }
    else if (codepoint < 0x10000)
    {
        out += (char)(0xE0 | (codepoint >> 12));
        out += (char)(0x80 | ((codepoint >> 6) & 0x3F));
        out += (char)(0x80 | (codepoint & 0x3F));
    }
    else
    {
        out += (char)(0xF0 | (codepoint >> 18));
        out += (char)(0x80 | ((codepoint >> 12) & 0x3F));
        out += (char)(0x80 | ((codepoint >> 6) & 0x3F));
        out += (char)(0x80 | (codepoint & 0x3F));
    }
}
}

bool shellLoadFont(ShellTerminal& term, const std::string& path)
{
    if (term.ownsFont) shellUnloadFont(term);

    Font loaded = LoadFontEx(path.c_str(), (int)(Constants::SHELL_FONT_SIZE * 2.0f), nullptr, 0);
    if (!IsFontValid(loaded))
    {
        TraceLog(LOG_WARNING, "Unable to load the terminal font '%s'.", path.c_str());
        term.font = GetFontDefault();
        term.ownsFont = false;
        return false;
    }

    SetTextureFilter(loaded.texture, TEXTURE_FILTER_BILINEAR);
    term.font = loaded;
    term.ownsFont = true;
    return true;
}

void shellUnloadFont(ShellTerminal& term)
{
    if (term.ownsFont) UnloadFont(term.font);
    term.ownsFont = false;
    term.font = Font{};
}

bool shellStart(ShellTerminal& term)
{
#if defined(__linux__)
    if (term.running) return true;

    // leftover pty from a shell that exited on its own
    if (term.masterFd >= 0)
    {
        close(term.masterFd);
        term.masterFd = -1;
    }
    if (term.childPid > 0)
    {
        int status = 0;
        kill(term.childPid, SIGKILL);
        waitpid(term.childPid, &status, 0);
        term.childPid = -1;
    }

    term.lines.assign(1, std::string());
    term.cursorRow = 0;
    term.cursorCol = 0;
    term.viewOffset = 0;
    term.parseState = PARSE_NORMAL;
    term.csiBuffer.clear();
    term.status.clear();
    term.cwd.clear();

    // memory-only bashrc so we dont touch the disk
    std::string rcPath;
    int rcFd = -1;
#if defined(__linux__)
    rcFd = memfd_create("looseletters-bashrc", 0);
    if (rcFd >= 0)
    {
        std::string rcText =
            "if [ -f ~/.bashrc ]; then . ~/.bashrc; fi\n"
            "PS1='$PWD \\$ '\n";
        const char* cursor = rcText.data();
        std::size_t left = rcText.size();
        while (left > 0)
        {
            ssize_t written = write(rcFd, cursor, left);
            if (written <= 0) break;
            cursor += written;
            left -= (std::size_t)written;
        }
        lseek(rcFd, 0, SEEK_SET);
        char link[64];
        std::snprintf(link, sizeof(link), "/proc/self/fd/%d", rcFd);
        rcPath = link;
    }
#endif

    struct winsize size{};
    size.ws_row = (unsigned short)std::max(3, term.rows);
    size.ws_col = (unsigned short)std::max(20, term.cols);

    int master = -1;
    pid_t pid = forkpty(&master, nullptr, nullptr, &size);
    if (pid < 0)
    {
        term.status = "Cannot open a pseudo terminal.";
        return false;
    }

    if (pid == 0)
    {
        setenv("TERM", "xterm-256color", 1);
        if (!rcPath.empty())
            execl("/bin/bash", "bash", "--rcfile", rcPath.c_str(), "-i",
                  static_cast<char*>(nullptr));
        execl("/bin/bash", "bash", "-i", static_cast<char*>(nullptr));
        execl("/bin/sh", "sh", "-i", static_cast<char*>(nullptr));
        _exit(127);
    }

    int flags = fcntl(master, F_GETFL, 0);
    if (flags >= 0) fcntl(master, F_SETFL, flags | O_NONBLOCK);
    fcntl(master, F_SETFD, FD_CLOEXEC);
    if (rcFd >= 0) close(rcFd);

    term.masterFd = master;
    term.childPid = (int)pid;
    term.running = true;
    return true;
#else
    (void)term;
    term.status = "The shell works on Linux only.";
    return false;
#endif
}

void shellStop(ShellTerminal& term)
{
#if defined(__linux__)
    if (term.masterFd >= 0)
    {
        close(term.masterFd);
        term.masterFd = -1;
    }

    if (term.childPid > 0)
    {
        kill(term.childPid, SIGHUP);

        int status = 0;
        bool reaped = false;
        for (int i = 0; i < 50; i++)
        {
            if (waitpid(term.childPid, &status, WNOHANG) == term.childPid)
            {
                reaped = true;
                break;
            }
            usleep(2000);
        }
        if (!reaped)
        {
            kill(term.childPid, SIGKILL);
            waitpid(term.childPid, &status, 0);
        }
    }
#endif
    term.childPid = -1;
    term.running = false;
    term.cwd.clear();
}

void shellFeed(ShellTerminal& term, const char* data, std::size_t size)
{
    for (std::size_t i = 0; i < size; i++)
    {
        char c = data[i];

        switch (term.parseState)
        {
        case PARSE_NORMAL:
            if (c == '\r')
                term.cursorCol = 0;
            else if (c == '\n')
            {
                term.cursorRow++;
                ensureRow(term);
                trimScrollback(term);
            }
            else if (c == '\b')
            {
                if (term.cursorCol > 0) term.cursorCol--;
            }
            else if (c == '\t')
            {
                int next = (term.cursorCol / 8 + 1) * 8;
                while (term.cursorCol < next && term.cursorCol < term.cols)
                    putChar(term, ' ');
            }
            else if ((unsigned char)c == 0x1b)
                term.parseState = PARSE_ESCAPE;
            else if ((unsigned char)c >= 0x20)
                putChar(term, c);
            break;

        case PARSE_ESCAPE:
            if (c == '[')
            {
                term.csiBuffer.clear();
                term.parseState = PARSE_CSI;
            }
            else if (c == ']' || c == 'P' || c == '^' || c == '_')
                term.parseState = PARSE_STRING;
            else if (c == '(' || c == ')' || c == '*' || c == '+' || c == '#' || c == '%')
                term.parseState = PARSE_ESCAPE_ONE;
            else
                term.parseState = PARSE_NORMAL;
            break;

        case PARSE_CSI:
            if (c >= 0x40 && c <= 0x7E)
            {
                term.csiBuffer += c;
                handleCsi(term, term.csiBuffer);
                term.csiBuffer.clear();
                term.parseState = PARSE_NORMAL;
            }
            else if (c >= 0x20 && c < 0x40)
            {
                term.csiBuffer += c;
                if (term.csiBuffer.size() > MAX_CSI)
                {
                    term.csiBuffer.clear();
                    term.parseState = PARSE_NORMAL;
                }
            }
            else if (c == 0x1b)
                term.parseState = PARSE_ESCAPE;
            else
            {
                term.csiBuffer.clear();
                term.parseState = PARSE_NORMAL;
            }
            break;

        case PARSE_STRING:
            if (c == 0x07)
                term.parseState = PARSE_NORMAL;
            else if (c == 0x1b)
                term.parseState = PARSE_STRING_ESC;
            break;

        case PARSE_STRING_ESC:
            term.parseState = (c == '\\') ? PARSE_NORMAL : PARSE_STRING;
            break;

        case PARSE_ESCAPE_ONE:
        default:
            term.parseState = PARSE_NORMAL;
            break;
        }
    }
}

void shellUpdate(ShellTerminal& term)
{
#if defined(__linux__)
    if (term.masterFd < 0) return;

    char buffer[8192];
    int total = 0;
    bool eof = false;
    for (;;)
    {
        ssize_t readBytes = read(term.masterFd, buffer, sizeof(buffer));
        if (readBytes > 0)
        {
            shellFeed(term, buffer, (std::size_t)readBytes);
            total += (int)readBytes;
            if (total >= 65536) break; // dont stall the frame
            continue;
        }
        if (readBytes == 0)
        {
            eof = true;
            break;
        }
        if (errno == EINTR) continue;
        if (errno != EAGAIN && errno != EWOULDBLOCK) eof = true;
        break; // EIO = shell closed the pty
    }

    if (term.running && term.childPid > 0)
    {
        char link[64];
        std::snprintf(link, sizeof(link), "/proc/%d/cwd", term.childPid);
        char path[4096];
        ssize_t length = readlink(link, path, sizeof(path) - 1);
        if (length > 0)
        {
            path[length] = '\0';
            term.cwd.assign(path, (std::size_t)length);
        }

        int status = 0;
        if (waitpid(term.childPid, &status, WNOHANG) == term.childPid)
        {
            term.running = false;
            term.childPid = -1;
            const char* message = "\r\n[process exited. Press Enter to start a new shell.]\r\n";
            shellFeed(term, message, std::char_traits<char>::length(message));
        }
    }

    // child is gone, close the pty
    if (eof && !term.running && term.childPid <= 0 && term.masterFd >= 0)
    {
        close(term.masterFd);
        term.masterFd = -1;
    }
#else
    (void)term;
#endif
}

void shellHandleInput(ShellTerminal& term)
{
    if (!term.running) {
        if (IsKeyPressed(KEY_ENTER)) shellStart(term);
        return;
    }

    bool ctrl = IsKeyDown(KEY_LEFT_CONTROL) || IsKeyDown(KEY_RIGHT_CONTROL);
    bool shift = IsKeyDown(KEY_LEFT_SHIFT) || IsKeyDown(KEY_RIGHT_SHIFT);

    if (ctrl && shift && IsKeyPressed(KEY_V))
    {
        const char* clip = GetClipboardText();
        if (clip != nullptr)
        {
            std::string pasted;
            for (const char* p = clip; *p != '\0'; p++)
                pasted += (*p == '\n') ? '\r' : *p;
            writeAll(term, pasted);
        }
        return;
    }

    if (ctrl && !shift) {
        // ctrl+a..ctrl+z to control bytes
        for (int key = KEY_A; key <= KEY_Z; key++)
        {
            if (IsKeyPressed(key))
                writeAll(term, std::string(1, (char)(key - KEY_A + 1)));
        }
    }

    if (IsKeyPressed(KEY_ENTER) || IsKeyPressed(KEY_KP_ENTER))
        writeAll(term, "\r");
    if (IsKeyPressed(KEY_TAB))
        writeAll(term, "\t");
    if (IsKeyPressed(KEY_BACKSPACE))
        writeAll(term, "\x7f");
    if (IsKeyPressed(KEY_ESCAPE))
        writeAll(term, "\x1b");
    if (IsKeyPressed(KEY_DELETE))
        writeAll(term, "\x1b[3~");
    if (IsKeyPressed(KEY_UP))
        writeAll(term, "\x1b[A");
    if (IsKeyPressed(KEY_DOWN))
        writeAll(term, "\x1b[B");
    if (IsKeyPressed(KEY_RIGHT))
        writeAll(term, "\x1b[C");
    if (IsKeyPressed(KEY_LEFT))
        writeAll(term, "\x1b[D");
    if (IsKeyPressed(KEY_HOME))
        writeAll(term, "\x1b[H");
    if (IsKeyPressed(KEY_END))
        writeAll(term, "\x1b[F");
    if (IsKeyPressed(KEY_PAGE_UP))
        shellScroll(term, term.rows / 2);
    if (IsKeyPressed(KEY_PAGE_DOWN))
        shellScroll(term, -term.rows / 2);

    int codepoint = GetCharPressed();
    while (codepoint > 0)
    {
        if (codepoint >= 32)
        {
            std::string utf8;
            appendUtf8(utf8, codepoint);
            writeAll(term, utf8);
        }
        codepoint = GetCharPressed();
    }
}

void shellResize(ShellTerminal& term, int rows, int cols)
{
    rows = std::max(3, rows);
    cols = std::max(20, cols);
    if (rows == term.rows && cols == term.cols) return;

    term.rows = rows;
    term.cols = cols;
    term.cursorCol = std::min(term.cursorCol, cols - 1);

#if defined(__linux__)
    if (term.masterFd >= 0)
    {
        struct winsize size{};
        size.ws_row = (unsigned short)rows;
        size.ws_col = (unsigned short)cols;
        ioctl(term.masterFd, TIOCSWINSZ, &size);
        if (term.running && term.childPid > 0) kill(term.childPid, SIGWINCH);
    }
#endif
}

void shellScroll(ShellTerminal& term, int lines)
{
    int maxOffset = std::max(0, (int)term.lines.size() - term.rows);

    term.viewOffset = std::max(0, std::min(maxOffset, term.viewOffset + lines));
}

void shellLayout(ShellTerminal& term, Rectangle body, int& rows, int& cols)
{
    float cellWidth = IsFontValid(term.font)
        ? std::max(1.0f, MeasureTextEx(term.font, "M", Constants::SHELL_FONT_SIZE, 0).x)
        : 10.0f;
    float cellHeight = Constants::SHELL_FONT_SIZE * 1.3f;

    float availW = std::max(0.0f, body.width - Constants::SHELL_PADDING * 2.0f);
    float availH = std::max(0.0f, body.height - Constants::SHELL_PADDING * 2.0f);

    cols = std::max(20, (int)(availW / cellWidth));
    rows = std::max(3, (int)(availH / cellHeight));
}

void shellDraw(ShellTerminal& term, Rectangle body)
{
    DrawRectangleRec(body, Color{14, 16, 20, 255});
    if (!IsFontValid(term.font)) return;

    float cellWidth = std::max(1.0f, MeasureTextEx(term.font, "M", Constants::SHELL_FONT_SIZE, 0).x);
    float cellHeight = Constants::SHELL_FONT_SIZE * 1.3f;
    float left = body.x + Constants::SHELL_PADDING;
    float top = body.y + Constants::SHELL_PADDING;

    int total = (int)term.lines.size();
    int maxOffset = std::max(0, total - term.rows);
    term.viewOffset = std::max(0, std::min(maxOffset, term.viewOffset));
    int first = std::max(0, total - term.rows - term.viewOffset);

    BeginScissorMode((int)body.x, (int)body.y, (int)body.width, (int)body.height);

    std::string visible;
    for (int i = 0; i < term.rows; i++)
    {
        int index = first + i;
        if (index >= total) break;

        const std::string& line = term.lines[(std::size_t)index];
        std::size_t length = std::min(line.size(), (std::size_t)term.cols);
        visible.assign(line, 0, length);
        if (visible.empty()) continue;

        DrawTextEx(term.font, visible.c_str(),
                   {left, top + i * cellHeight}, Constants::SHELL_FONT_SIZE, 0,
                   Color{205, 210, 220, 255});
    }

    bool blinkOn = (int)(GetTime() * Constants::CURSOR_BLINK_RATE) % 2 == 0;
    if (term.viewOffset == 0 && blinkOn && term.cursorRow >= first &&
        term.cursorRow < first + term.rows && term.cursorCol < term.cols)
    {
        float x = left + term.cursorCol * cellWidth;
        float y = top + (term.cursorRow - first) * cellHeight;
        DrawRectangle((int)x, (int)y,
                      (int)std::max(3.0f, cellWidth), (int)cellHeight,
                      Color{175, 205, 245, 110});
    }

    EndScissorMode();

    if (term.viewOffset > 0)
    {
        const char* label = TextFormat("scrolled up %d lines (PageDown for newer)", term.viewOffset);
        Vector2 size = MeasureTextEx(term.font, label, 14, 0);
        DrawTextEx(term.font, label,
                   {body.x + body.width - size.x - Constants::SHELL_PADDING, body.y + 2},
                   14, 0, Color{150, 156, 166, 255});
    }

    if (!term.status.empty())
        DrawTextEx(term.font, term.status.c_str(),
                   {left, body.y + body.height - cellHeight - 2},
                   Constants::SHELL_FONT_SIZE, 0, Color{230, 150, 140, 255});
}
