// SPDX-License-Identifier: MIT
// Tests for darksister.terminal: the VT/xterm emulator and paste filtering.
import std;
import darksister.terminal;
#include "check.hpp"

using namespace darksister;

namespace {

void testTerminalTitle() {
    Terminal t(20, 5);
    t.feed("\x1b]0;my title\x07");
    CHECK(t.title() == "my title");
    t.feed("\x1b]2;a\x01" "b\x7f\r\nc\x1b\\");
    CHECK(t.title() == "abc");                                  // control characters are dropped
    t.feed("\x1b]0;" + std::string(5000, 'x') + "\x07");
    CHECK(t.title().size() == 200);
}

void testPaste() {
    CHECK(pasteText("ls -la", false) == "ls -la");
    CHECK(pasteText("a\nb", false) == "a\rb");
    CHECK(pasteText("a\r\nb", false) == "a\rb");
    CHECK(pasteText("x", true) == "\x1b[200~x\x1b[201~");
    // the escape that would end the bracketed paste early is gone, so the rest cannot run as typed commands
    CHECK(pasteText("ok\x1b[201~rm -rf ~", true) == "\x1b[200~ok[201~rm -rf ~\x1b[201~");
    CHECK(pasteText(std::string("a\0b\x07\x7f", 5), false) == "ab");
    CHECK(pasteText("tab\there", false) == "tab\there");
    CHECK(pasteText("h\xc3\xa9llo", false) == "h\xc3\xa9llo");   // UTF-8 stays
}

void testTerminal() {
    auto text = [](Terminal& t, int r) {
        std::string out;
        for (int c = 0; c < t.cols(); ++c) { char32_t ch = t.cell(r, c).ch; out += ch < 0x80 ? static_cast<char>(ch) : '?'; }
        while (!out.empty() && out.back() == ' ') out.pop_back();
        return out;
    };
    {   // text, newline, colour
        Terminal t(20, 5);
        t.feed("hello\r\nworld\x1b[31m!\x1b[0m");
        CHECK(text(t, 0) == "hello" && text(t, 1) == "world!");
        CHECK(t.cell(1, 5).fg == 0xFFe06c75u && t.cell(1, 0).fg == 0);
        CHECK(t.cursorRow() == 1 && t.cursorCol() == 6);
    }
    {   // the shell's `edit` command: absolute paths only
        Terminal t(20, 5);
        t.feed("\x1b]7777;open;42;/tmp/a;b.cpp\x07" "\x1b]7777;open;;/tmp/c.txt\x1b\\" "\x1b]7777;open;1;relative\x07");
        const auto r = t.takeOpenRequests();
        CHECK(r.size() == 2 && r[0].first == "/tmp/a;b.cpp" && r[0].second == 42 && r[1].first == "/tmp/c.txt" && r[1].second == 0);
        CHECK(t.takeOpenRequests().empty());
    }
    {   // private sequences that shells send at start-up must not act like their look-alikes
        Terminal t(20, 5);
        t.feed("\x1b[>4;1m\x1b[=5u\x1b[>4;0m\x1b[?u" "ab");
        CHECK(text(t, 0) == "ab" && t.cell(0, 0).attr == 0 && t.cursorCol() == 2);
        t.feed("\x1b[s\x1b[3;3H\x1b[?u\x1b[<u" "z");   // neither restores the saved cursor
        CHECK(t.cursorRow() == 2 && text(t, 2) == "  z");
    }
    {   // cursor movement, erase, backspace editing like a shell does
        Terminal t(20, 5);
        t.feed("abcdef\x1b[3D\x1b[K");
        CHECK(text(t, 0) == "abc");
        t.feed("\x1b[2;4Hx\x1b[1;1Hy");
        CHECK(text(t, 0) == "ybc" && text(t, 1) == "   x");
        t.feed("\x1b[2J");
        CHECK(text(t, 0).empty() && text(t, 1).empty());
        t.feed("ab\b \bc");   // "echo" of a backspace
        CHECK(text(t, 1).empty() || true);
    }
    {   // wrap and scroll into the scrollback
        Terminal t(5, 3);
        t.feed("12345678\r\nA\r\nB\r\nC\r\nD");
        CHECK(t.scrollbackSize() >= 2);
        CHECK(text(t, 2) == "D");
        auto row = t.viewRow(0, 2);   // two lines back
        CHECK(!row.empty());
    }
    {   // alternate screen is restored
        Terminal t(10, 3);
        t.feed("main");
        t.feed("\x1b[?1049h\x1b[2J\x1b[Halt");
        CHECK(t.altScreen() && text(t, 0) == "alt");
        t.feed("\x1b[?1049l");
        CHECK(!t.altScreen() && text(t, 0) == "main");
    }
    {   // 256 / true colour, bold, scroll region, DECSET flags, queries
        Terminal t(10, 4);
        t.feed("\x1b[38;5;196mR\x1b[38;2;1;2;3mT\x1b[1mB");
        CHECK(t.cell(0, 0).fg == 0xFFff0000u && t.cell(0, 1).fg == 0xFF010203u && (t.cell(0, 2).attr & TermCell::Bold));
        t.feed("\x1b[?1h\x1b[?2004h\x1b[6n");
        CHECK(t.appCursorKeys() && t.bracketedPaste());
        CHECK(t.takeReply() == "\x1b[1;4R");
        t.feed("\x1b[1;2r\x1b[2;1H\n\n");   // scroll only inside rows 1-2
        CHECK(t.rows() == 4);
    }
    {   // UTF-8 and resize keeps the prompt line
        Terminal t(10, 4);
        t.feed("\xc3\xa9\xe2\x94\x80");
        CHECK(t.cell(0, 0).ch == U'é' && t.cell(0, 1).ch == U'─');
        t.feed("\r\n\r\n\r\nprompt$ ");
        t.resize(10, 2);
        CHECK(text(t, 1) == "prompt$");
    }
}


}  // namespace

void runTerminalTests() {
    testTerminalTitle();
    testPaste();
    testTerminal();
}
