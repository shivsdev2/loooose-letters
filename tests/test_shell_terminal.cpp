#include "test_framework.hpp"
#include "shell_terminal.hpp"

#include <chrono>
#include <string>
#include <thread>

#if defined(__linux__)
#include <unistd.h>
#endif

namespace
{
ShellTerminal makeTerminal(int rows = 24, int cols = 80)
{
    ShellTerminal term;
    term.rows = rows;
    term.cols = cols;
    term.lines.assign(1, std::string());
    return term;
}

void feed(ShellTerminal& term, const std::string& text)
{
    shellFeed(term, text.data(), text.size());
}

std::string joinedLines(const ShellTerminal& term)
{
    std::string joined;
    for (const std::string& line : term.lines)
    {
        joined += line;
        joined += ' ';
    }
    return joined;
}
}

TEST_CASE(feedWrap)
{
    ShellTerminal term = makeTerminal(24, 5);
    feed(term, "abcdefg");

    REQUIRE(term.lines.size() == std::size_t(2));
    CHECK_EQ(term.lines[0], std::string("abcde"));
    CHECK_EQ(term.lines[1], std::string("fg"));
    CHECK_EQ(term.cursorRow, 1);
    CHECK_EQ(term.cursorCol, 2);
}

TEST_CASE(feedCrLfBackspace)
{
    ShellTerminal term = makeTerminal(24, 10);
    feed(term, "abc");
    CHECK_EQ(term.cursorRow, 0);
    CHECK_EQ(term.cursorCol, 3);
    CHECK_EQ(term.lines[0], std::string("abc"));

    feed(term, "\r");
    feed(term, "X");
    CHECK_EQ(term.lines[0], std::string("Xbc"));
    CHECK_EQ(term.cursorCol, 1);

    feed(term, "\bZ");
    CHECK_EQ(term.lines[0], std::string("Zbc"));
    CHECK_EQ(term.cursorCol, 1);

    feed(term, "\n");
    CHECK_EQ(term.cursorRow, 1);
    CHECK_EQ(term.cursorCol, 1);

    feed(term, "hi");
    REQUIRE(term.lines.size() == std::size_t(2));
    CHECK_EQ(term.lines[1], std::string(" hi"));
    CHECK_EQ(term.cursorCol, 3);
}

TEST_CASE(feedTabs)
{
    ShellTerminal term = makeTerminal(24, 20);
    feed(term, "a\tb");

    CHECK_EQ(term.lines[0], std::string("a       b"));
    CHECK_EQ(term.cursorCol, 9);
}

TEST_CASE(feedBlankLines)
{
    ShellTerminal term = makeTerminal(24, 10);
    feed(term, "a\r\n\r\nb");

    CHECK_EQ(term.lines, (std::vector<std::string>{ "a", "", "b" }));
    CHECK_EQ(term.cursorRow, 2);
    CHECK_EQ(term.cursorCol, 1);
}

TEST_CASE(feedControlChars)
{
    ShellTerminal term = makeTerminal(24, 20);
    feed(term, "a\x07" "b\x01" "c");

    CHECK_EQ(term.lines[0], std::string("abc"));
    CHECK_EQ(term.cursorCol, 3);
}

TEST_CASE(feedCursorMove)
{
    ShellTerminal term = makeTerminal(24, 10);
    feed(term, "hello");
    CHECK_EQ(term.cursorCol, 5);

    feed(term, "\x1b[D");
    CHECK_EQ(term.cursorCol, 4);

    feed(term, "\x1b[2D");
    CHECK_EQ(term.cursorCol, 2);

    feed(term, "\x1b[3C");
    CHECK_EQ(term.cursorCol, 5);

    feed(term, "\x1b[G");
    CHECK_EQ(term.cursorCol, 0);

    feed(term, "\x1b[4G");
    CHECK_EQ(term.cursorCol, 3);

    feed(term, "\x1b[99G");
    CHECK_EQ(term.cursorCol, 9);

    feed(term, "\x1b[C");
    CHECK_EQ(term.cursorCol, 9);
}

TEST_CASE(feedCursorVertical)
{
    ShellTerminal term = makeTerminal(24, 10);
    term.lines = { "zero", "one", "two", "three" };
    term.cursorRow = 0;
    term.cursorCol = 3;

    feed(term, "\x1b[B");
    CHECK_EQ(term.cursorRow, 1);

    feed(term, "\x1b[2B");
    CHECK_EQ(term.cursorRow, 3);

    feed(term, "\x1b[99B");
    CHECK_EQ(term.cursorRow, 4);

    feed(term, "\x1b[A");
    CHECK_EQ(term.cursorRow, 3);

    feed(term, "\x1b[2A");
    CHECK_EQ(term.cursorRow, 1);

    feed(term, "\x1b[E");
    CHECK_EQ(term.cursorRow, 2);
    CHECK_EQ(term.cursorCol, 0);

    feed(term, "\x1b[F");
    CHECK_EQ(term.cursorRow, 1);
    CHECK_EQ(term.cursorCol, 0);

    feed(term, "\x1b[2F");
    CHECK_EQ(term.cursorRow, 0);
    CHECK_EQ(term.cursorCol, 0);
}

TEST_CASE(feedCursorPosition)
{
    ShellTerminal term = makeTerminal(4, 10);
    term.lines = { "0", "1", "2", "3", "4", "5", "6", "7", "8", "9" };
    term.cursorRow = 0;
    term.cursorCol = 0;

    // 10 lines, 4 visible: top row is 6
    feed(term, "\x1b[H");
    CHECK_EQ(term.cursorRow, 6);
    CHECK_EQ(term.cursorCol, 0);

    feed(term, "\x1b[2;5H");
    CHECK_EQ(term.cursorRow, 7);
    CHECK_EQ(term.cursorCol, 4);

    feed(term, "\x1b[99;99f");
    CHECK_EQ(term.cursorRow, 10);
    CHECK_EQ(term.cursorCol, 9);
}

TEST_CASE(feedEraseDisplay)
{
    ShellTerminal term = makeTerminal(24, 10);
    term.lines = { "alpha", "beta", "gamma", "delta" };
    term.cursorRow = 1;
    term.cursorCol = 2;

    feed(term, "\x1b[J");
    CHECK_EQ(term.lines, (std::vector<std::string>{ "alpha", "be" }));

    term.lines = { "alpha", "beta", "gamma", "delta" };
    term.cursorRow = 2;
    term.cursorCol = 1;
    feed(term, "\x1b[1J");
    CHECK_EQ(term.lines, (std::vector<std::string>{ " amma", "delta" }));
    CHECK_EQ(term.cursorRow, 0);
    CHECK_EQ(term.cursorCol, 1);

    term.lines = { "alpha", "beta" };
    term.cursorRow = 1;
    term.cursorCol = 3;
    feed(term, "\x1b[2J");
    CHECK_EQ(term.lines, (std::vector<std::string>{ "" }));
    CHECK_EQ(term.cursorRow, 0);
    CHECK_EQ(term.cursorCol, 0);

    term.lines = { "alpha", "beta" };
    term.cursorRow = 1;
    term.cursorCol = 1;
    feed(term, "\x1b[3J");
    CHECK_EQ(term.lines, (std::vector<std::string>{ "" }));
}

TEST_CASE(feedEraseLine)
{
    ShellTerminal term = makeTerminal(24, 10);

    auto resetLine = [&]()
    {
        term.lines = { "abcdefgh" };
        term.cursorRow = 0;
        term.cursorCol = 3;
    };

    resetLine();
    feed(term, "\x1b[K");
    CHECK_EQ(term.lines[0], std::string("abc"));

    resetLine();
    feed(term, "\x1b[1K");
    CHECK_EQ(term.lines[0], std::string("   defgh"));

    resetLine();
    feed(term, "\x1b[2K");
    CHECK_EQ(term.lines[0], std::string(""));
}

TEST_CASE(feedDeleteChars)
{
    ShellTerminal term = makeTerminal(24, 10);
    term.lines = { "abcdef" };
    term.cursorRow = 0;
    term.cursorCol = 2;

    feed(term, "\x1b[P");
    CHECK_EQ(term.lines[0], std::string("abdef"));

    feed(term, "\x1b[2P");
    CHECK_EQ(term.lines[0], std::string("abf"));

    term.lines = { "abcdef" };
    term.cursorCol = 2;
    feed(term, "\x1b[X");
    CHECK_EQ(term.lines[0], std::string("ab def"));

    term.lines = { "abcdef" };
    term.cursorCol = 2;
    feed(term, "\x1b[3X");
    CHECK_EQ(term.lines[0], std::string("ab   f"));
}

TEST_CASE(feedPrivateModes)
{
    ShellTerminal term = makeTerminal(24, 10);
    feed(term, "a\x1b[?25lb");
    CHECK_EQ(term.lines[0], std::string("ab"));

    feed(term, "\x1b[31mred\x1b[0m");
    CHECK_EQ(term.lines[0], std::string("abred"));

    feed(term, "\x1b[12z!");
    CHECK_EQ(term.lines[0], std::string("abred!"));
}

TEST_CASE(feedBadCsi)
{
    ShellTerminal term = makeTerminal(24, 10);
    feed(term, "a\x1b[31\x01ok");
    CHECK_EQ(term.lines[0], std::string("aok"));
    CHECK_EQ(term.parseState, 0);

    ShellTerminal overlong = makeTerminal(24, 10);
    feed(overlong, "\x1b[");
    feed(overlong, std::string(65, '1'));
    feed(overlong, "A");
    CHECK_EQ(overlong.lines[0], std::string("A"));
    CHECK_EQ(overlong.parseState, 0);
}

TEST_CASE(feedOscDcs)
{
    ShellTerminal term = makeTerminal(24, 10);
    feed(term, "a\x1b]0;window title\x07" "b");
    CHECK_EQ(term.lines[0], std::string("ab"));

    term.lines.assign(1, std::string());
    term.cursorRow = 0;
    term.cursorCol = 0;
    feed(term, "a\x1b]0;title\x1b\\b");
    CHECK_EQ(term.lines[0], std::string("ab"));

    term.lines.assign(1, std::string());
    term.cursorRow = 0;
    term.cursorCol = 0;
    feed(term, "a\x1bPpayload\x1b\\b");
    CHECK_EQ(term.lines[0], std::string("ab"));

    term.lines.assign(1, std::string());
    term.cursorRow = 0;
    term.cursorCol = 0;
    feed(term, "\x1b(Bhi");
    CHECK_EQ(term.lines[0], std::string("hi"));
    CHECK_EQ(term.parseState, 0);
}

TEST_CASE(feedIncompleteEsc)
{
    ShellTerminal term = makeTerminal(24, 10);
    feed(term, "a\x1b[");
    CHECK_EQ(term.lines[0], std::string("a"));
    CHECK_EQ(term.parseState, 2);
    CHECK_EQ(term.csiBuffer, std::string(""));

    feed(term, "31mb");
    CHECK_EQ(term.lines[0], std::string("ab"));
    CHECK_EQ(term.parseState, 0);
    CHECK_EQ(term.csiBuffer, std::string(""));
}

TEST_CASE(feedScrollback)
{
    ShellTerminal term = makeTerminal(24, 80);
    term.lines.assign(1, std::string());
    term.cursorRow = 0;
    term.cursorCol = 0;
    term.viewOffset = 10;

    std::string output;
    output.reserve(5100 * 3);
    for (int i = 0; i < 5100; i++)
        output += "x\r\n";
    feed(term, output);

    CHECK_EQ(term.lines.size(), std::size_t(5000));
    CHECK(term.cursorRow < static_cast<int>(term.lines.size()));
    CHECK_EQ(term.lines[term.lines.size() - 2], std::string("x"));
    CHECK_EQ(term.lines.back(), std::string(""));
    CHECK_EQ(term.viewOffset, 0);
}

TEST_CASE(scrollClamp)
{
    ShellTerminal term = makeTerminal(10, 80);
    term.lines.assign(100, std::string("line"));

    shellScroll(term, 10);
    CHECK_EQ(term.viewOffset, 10);

    shellScroll(term, 1000);
    CHECK_EQ(term.viewOffset, 90);

    shellScroll(term, -5);
    CHECK_EQ(term.viewOffset, 85);

    shellScroll(term, -1000);
    CHECK_EQ(term.viewOffset, 0);

    ShellTerminal small = makeTerminal(10, 80);
    small.lines.assign(3, std::string("line"));
    shellScroll(small, 5);
    CHECK_EQ(small.viewOffset, 0);
}

TEST_CASE(resizeMin)
{
    ShellTerminal term = makeTerminal(24, 80);
    term.cursorCol = 70;

    shellResize(term, 1, 5);
    CHECK_EQ(term.rows, 3);
    CHECK_EQ(term.cols, 20);
    CHECK_EQ(term.cursorCol, 19);

    shellResize(term, 10, 40);
    CHECK_EQ(term.rows, 10);
    CHECK_EQ(term.cols, 40);
    CHECK_EQ(term.cursorCol, 19);

    term.cursorCol = 35;
    shellResize(term, 10, 40);
    CHECK_EQ(term.cursorCol, 35);
}

TEST_CASE(layoutMin)
{
    ShellTerminal term;
    int rows = 0;
    int cols = 0;

    // no font: 10px cells, 22.1px tall => 30 cols, 10 rows
    shellLayout(term, Rectangle{ 0.0f, 0.0f, 316.0f, 240.0f }, rows, cols);
    CHECK_EQ(cols, 30);
    CHECK_EQ(rows, 10);

    shellLayout(term, Rectangle{ 0.0f, 0.0f, 1.0f, 1.0f }, rows, cols);
    CHECK_EQ(cols, 20);
    CHECK_EQ(rows, 3);
}

TEST_CASE(unloadFont)
{
    ShellTerminal term;
    term.ownsFont = false;
    shellUnloadFont(term);

    CHECK(!term.ownsFont);
    CHECK_EQ(term.font.texture.id, 0u);
}

#if defined(__linux__)
TEST_CASE(startStop)
{
    ShellTerminal term = makeTerminal(30, 100);
    term.lines = { "old" };
    term.cursorRow = 3;
    term.cursorCol = 5;
    term.viewOffset = 4;
    term.parseState = 2;
    term.csiBuffer = "partial";
    term.status = "stale";

    REQUIRE(shellStart(term));
    CHECK(term.running);
    CHECK(term.masterFd >= 0);
    CHECK(term.childPid > 0);
    CHECK_EQ(term.lines, (std::vector<std::string>{ "" }));
    CHECK_EQ(term.cursorRow, 0);
    CHECK_EQ(term.cursorCol, 0);
    CHECK_EQ(term.viewOffset, 0);
    CHECK_EQ(term.parseState, 0);
    CHECK_EQ(term.csiBuffer, std::string(""));
    CHECK_EQ(term.status, std::string(""));

    const int pid = term.childPid;
    const int fd = term.masterFd;
    CHECK(shellStart(term));
    CHECK_EQ(term.childPid, pid);
    CHECK_EQ(term.masterFd, fd);

    shellStop(term);
    CHECK(!term.running);
    CHECK_EQ(term.masterFd, -1);
    CHECK_EQ(term.childPid, -1);
}

TEST_CASE(startReadOutput)
{
    ShellTerminal term = makeTerminal(24, 80);
    REQUIRE(shellStart(term));

    const char command[] = "printf '__LOOSE_SHELL_TEST__\\n'\r";
    REQUIRE(write(term.masterFd, command, sizeof(command) - 1) ==
            static_cast<ssize_t>(sizeof(command) - 1));

    bool found = false;
    for (int attempt = 0; attempt < 300 && !found; attempt++)
    {
        shellUpdate(term);
        found = joinedLines(term).find("__LOOSE_SHELL_TEST__") != std::string::npos;
        if (!found)
            std::this_thread::sleep_for(std::chrono::milliseconds(10));
    }

    CHECK(found);
    shellStop(term);
    CHECK(!term.running);
}

TEST_CASE(restartShell)
{
    ShellTerminal term = makeTerminal(24, 80);
    REQUIRE(shellStart(term));
    const int oldPid = term.childPid;

    const char command[] = "exit\r";
    REQUIRE(write(term.masterFd, command, sizeof(command) - 1) ==
            static_cast<ssize_t>(sizeof(command) - 1));

    bool exited = false;
    for (int attempt = 0; attempt < 300 && !exited; attempt++)
    {
        shellUpdate(term);
        exited = !term.running && term.masterFd == -1;
        if (!exited)
            std::this_thread::sleep_for(std::chrono::milliseconds(10));
    }

    REQUIRE(exited);
    CHECK_EQ(term.masterFd, -1);
    CHECK_EQ(term.childPid, -1);
    CHECK(joinedLines(term).find("process exited") != std::string::npos);

    REQUIRE(shellStart(term));
    CHECK(term.running);
    CHECK(term.masterFd >= 0);
    CHECK(term.childPid > 0);
    CHECK(term.childPid != oldPid);

    shellStop(term);
    CHECK(!term.running);
}
#endif
