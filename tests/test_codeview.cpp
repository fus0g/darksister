// SPDX-License-Identifier: MIT
// Tests for darksister.codeview: a document drawn as an editor, with the program's hooks.
import std;
import darksister.draw;
import darksister.font;
import darksister.geometry;
import darksister.input;
import darksister.syntax;
import darksister.textbuffer;
import darksister.textdocument;
import darksister.widgets;
import darksister.codeview;
#include "check.hpp"

using namespace darksister;

namespace {

void testCodeView(FontAtlas& font) {
    TextDocument d;
    d.buf.setText("int main() {\n\treturn 0;\n}\n");
    d.setPath("main.cpp");
    d.setCursor({1, 3});
    const ui::Theme theme;
    ui::CodeStyle style;
    ui::CodeView v;
    v.area = {0, 0, 400, 100};
    v.gutterW = 40;
    v.textX = 48;
    v.cell = 8;
    v.lineH = 18;
    auto count = [&](const ui::CodeView& view, TextDocument& doc) {
        DrawList dl;
        ui::Painter p{dl, font, 1.0f, theme};
        view.draw(p, doc, style);
        return dl.size();
    };
    const std::size_t plain = count(v, d);
    CHECK(plain > 20);                                           // text, numbers, highlight, gutter

    d.select({0, 0}, {2, 1});                                    // a selection: three selection bars instead of the two current-line highlights
    const std::size_t sel = count(v, d);
    CHECK(sel == plain + 1);
    d.setCursor({0, 0});

    std::vector<int> bgRows, gutterRows;
    int afterText = 0, afterGutter = 0;
    v.lineBackground = [&](int ln, float) { bgRows.push_back(ln); };
    v.gutterLine = [&](int ln, float) { gutterRows.push_back(ln); };
    v.afterText = [&](int, int, float) { ++afterText; };
    v.afterGutter = [&](int first, int last) { afterGutter = last - first + 1; };
    count(v, d);
    CHECK(bgRows == std::vector<int>({0, 1, 2, 3}) && gutterRows == bgRows);   // every visible row, the empty last line too
    CHECK(afterText == 1 && afterGutter == 4);

    int inlayDrawn = 0;
    const std::vector<ui::CodeInlay> hints = {{4, 30, [&](float, float) { ++inlayDrawn; }}};
    v.inlays = [&](int ln) { return ln == 0 ? &hints : nullptr; };
    count(v, d);
    CHECK(inlayDrawn == 1);

    int colored = 0;
    v.textColor = [&](int, Tok) { ++colored; return Color::rgb(0xff0000); };
    count(v, d);
    CHECK(colored > 10);                                         // asked for each visible character

    v.caret = ui::CodeView::Caret{10, 12, 0, 18};
    const std::size_t withCaret = count(v, d);
    v.caret.reset();
    CHECK(withCaret == count(v, d) + 1);

    d.scrollY = 1000;                                            // scrolled past the end: nothing to draw but the gutter background
    bgRows.clear();
    count(v, d);
    CHECK(bgRows.empty());
}

void testMinimap(FontAtlas& font) {
    TextDocument d;
    std::string text;
    for (int i = 0; i < 200; ++i) text += "int v" + std::to_string(i) + " = " + std::to_string(i) + ";\n";
    d.buf.setText(text);
    d.setPath("x.cpp");
    ui::Minimap mini;
    const Rect mm{300, 0, 100, 100};
    CHECK(mini.stale(d));
    const float maxScroll = 200 * 18 - 100;
    const auto m = mini.metrics(d, mm, 1.0f, maxScroll);
    CHECK(m.rowH == 3 && m.content == 603 && m.offset == 0);                 // 2.6 px rounds to 3; scrolled to the top
    d.scrollY = maxScroll;
    CHECK(mini.metrics(d, mm, 1.0f, maxScroll).offset == 503);                // the picture scrolls along (content - height)
    d.scrollY = 0;
    CHECK(mini.jumpTarget(d, mm, 1.0f, maxScroll, 18, 100, 0) == 0);          // the top clamps
    CHECK(mini.jumpTarget(d, mm, 1.0f, maxScroll, 18, 100, 99) > 0 && mini.jumpTarget(d, mm, 1.0f, maxScroll, 18, 100, 99) <= maxScroll);
    CHECK(ui::Minimap::hit(mm, 1.0f, 310, 50) && !ui::Minimap::hit(mm, 1.0f, 395, 50) && !ui::Minimap::hit(mm, 1.0f, 200, 50));
    const ui::Theme theme;
    DrawList dl;
    ui::Painter p{dl, font, 1.0f, theme};
    mini.draw(p, d, mm, 18, 100, maxScroll, false, ui::CodeStyle{});
    CHECK(!mini.stale(d) && dl.size() > 30);                                  // built, and bars for the visible rows
    d.buf.setText("x\n");
    CHECK(mini.stale(d));
    CHECK(ui::inScrollbar({0, 0, 400, 100}, 1.0f, 10, 390, 50) && !ui::inScrollbar({0, 0, 400, 100}, 1.0f, 0, 390, 50) && !ui::inScrollbar({0, 0, 400, 100}, 1.0f, 10, 100, 50));
    CHECK(ui::scrollbarDragTarget({0, 10, 400, 100}, 1000, 60) == 500 && ui::scrollbarDragTarget({0, 10, 400, 100}, 1000, 500) == 1000);
}

void testEditing() {
    TextDocument d;
    d.buf.setText("hello world\nsecond line\nthird\n");
    d.setPath("x.txt");
    const Rect area{0, 0, 400, 100};
    CHECK(ui::posAtPoint(d, area, 48, 18, 8, 48 + 8 * 3 + 2, 5) == Pos(0, 3));                // x -> column 3
    CHECK(ui::posAtPoint(d, area, 48, 18, 8, 48 + 8 * 3 + 5, 5) == Pos(0, 4));                // nearest column
    CHECK(ui::posAtPoint(d, area, 48, 18, 8, 10, 25) == Pos(1, 0));                           // in the gutter: column 0 of line 1
    CHECK(ui::posAtPoint(d, area, 48, 18, 8, 900, 5000) == Pos(3, 0));                        // past the end clamps to the last line (empty after the final newline)
    CHECK(ui::posAtPoint(d, area, 48, 18, 8, 48 + 100, 5, [](int, float) { return 2; }) == Pos(0, 2));   // inlays decide the column
    ui::ClickCounter cc;
    CHECK(cc.press(10, 10, 1) == 1 && cc.press(11, 10, 1) == 2 && cc.press(10, 11, 1) == 3 && cc.press(10, 10, 1) == 1);   // 1, 2, 3, then around
    CHECK(cc.press(200, 200, 1) == 1);                                                         // far away: starts over
    ui::ClickCounter c2;
    CHECK(pressInText(d, {0, 2}, false, c2, 10, 10, 1) && d.cursor == Pos(0, 2));
    CHECK(!pressInText(d, {0, 2}, false, c2, 10, 10, 1) && d.hasSelection() && d.selectedText() == "hello");   // double click: the word
    CHECK(!pressInText(d, {0, 2}, false, c2, 10, 10, 1) && d.selectedText().starts_with("hello world"));      // triple: the line
    ui::ClickCounter c3;
    pressInText(d, {0, 1}, false, c3, 500, 500, 1);
    pressInText(d, {0, 1}, false, c3, 900, 900, 1);
    ui::dragSelect(d, area, 18, {1, 4}, 50);
    CHECK(d.hasSelection());
    d.targetY = 0;
    ui::dragSelect(d, area, 18, {1, 4}, 150);
    CHECK(d.targetY == 9);                                                                     // below the area: scroll down
    ui::dragSelect(d, area, 18, {1, 4}, -50);
    CHECK(d.targetY == 0);
}

void testCaretAnimator() {
    TextDocument d;
    d.buf.setText("abc\ndef\n");
    d.setPath("x.txt");
    ui::CaretAnimator a;
    CHECK(!a.caret(d));
    CHECK(!a.step(d, 8, 8, 18, 1, 400, 100, 0.016f, false));                                 // first frame: jumps
    CHECK(a.caret(d) && a.xl == 8 && a.xr == 8 + 2 && a.yt == 1 && a.yb == 17);
    d.setCursor({1, 2});
    CHECK(a.step(d, 24, 8, 18, 1, 400, 100, 0.016f, false));                                 // glides towards the new position
    CHECK(a.xl > 8 && a.xl < 24 && a.yt > 1 && a.yt < 19);
    for (int i = 0; i < 100 && a.step(d, 24, 8, 18, 1, 400, 100, 0.016f, false); ++i) {}
    CHECK(a.xl == 24 && a.yt == 19 && !a.step(d, 24, 8, 18, 1, 400, 100, 0.016f, false));    // settles exactly
    d.setCursor({0, 0});
    CHECK(!a.step(d, 8, 8, 18, 1, 400, 100, 0.016f, true) && a.xl == 8);                     // snap
    TextDocument other;
    CHECK(!a.caret(other));                                                                  // belongs to the first document only
    float lo = 0, hi = 2;
    CHECK(!ui::CaretAnimator::chase(lo, hi, 5000, 5002, 0.016f, 400) && lo == 5000);         // far away: jump
}

KeyEvent key(Key k, bool ctrl = false, bool shift = false, bool alt = false, char32_t ch = 0, std::string text = {}) {
    KeyEvent e; e.key = k; e.ctrl = ctrl; e.shift = shift; e.alt = alt; e.ch = ch; e.text = std::move(text);
    return e;
}

void testEditorKey() {
    TextDocument d;
    d.buf.setText("one\ntwo\n");
    d.setPath("x.txt");
    std::string clipboard;
    const ui::EditorClipboard clip{[&] { return clipboard; }, [&](const std::string& t) { clipboard = t; }};
    CHECK(ui::editorKey(d, key(Key::Char, false, false, false, 'a', "X"), 10, clip) && d.buf.line(0) == "Xone");   // typed text
    CHECK(ui::editorKey(d, key(Key::Down), 10, clip) && d.cursor.line == 1);
    CHECK(ui::editorKey(d, key(Key::End, true), 10, clip) && d.cursor.line == 2);                                   // Ctrl+End: end of the document
    CHECK(ui::editorKey(d, key(Key::Char, true, false, false, 'z'), 10, clip) && d.buf.line(0) == "one");         // undo
    CHECK(ui::editorKey(d, key(Key::Char, true, true, false, 'z'), 10, clip) && d.buf.line(0) == "Xone");         // redo
    CHECK(ui::editorKey(d, key(Key::Char, true, false, false, 'a'), 10, clip) && d.hasSelection());
    CHECK(ui::editorKey(d, key(Key::Char, true, false, false, 'c'), 10, clip) && clipboard == "Xone\ntwo\n");
    CHECK(ui::editorKey(d, key(Key::Escape), 10, clip) && !d.hasSelection());
    d.setCursor({0, 1});
    CHECK(ui::editorKey(d, key(Key::Char, true, false, false, 'c'), 10, clip) && clipboard == "Xone\n");          // nothing selected: the line
    CHECK(ui::editorKey(d, key(Key::Char, true, false, false, 'x'), 10, clip) && d.buf.line(0) == "two");         // cut the line
    CHECK(ui::editorKey(d, key(Key::Char, true, false, false, 'v'), 10, clip) && d.buf.line(0).find("Xone") != std::string::npos);   // paste it back
    CHECK(ui::editorKey(d, key(Key::Backspace), 10, clip));
    CHECK(ui::editorKey(d, key(Key::Enter), 10, clip) && d.buf.lineCount() >= 3);
    CHECK(!ui::editorKey(d, key(Key::Char, true, false, false, 's'), 10, clip));                                    // the program's own shortcut
    CHECK(!ui::editorKey(d, key(Key::Tab, true), 10, clip) && !ui::editorKey(d, key(Key::F5), 10, clip));
    d.buf.setText("1\n2\n3\n4\n5\n6\n7\n");
    d.setCursor({0, 0});
    CHECK(ui::editorKey(d, key(Key::PageDown), 4, clip) && d.cursor.line == 3);                                     // pageRows - 1
}

void testReveal() {
    TextDocument d;
    std::string text;
    for (int i = 0; i < 100; ++i) text += std::string(200, 'x') + "\n";
    d.buf.setText(text);
    d.setCursor({50, 150});
    ui::revealCursor(d, 180, 400, 18, 8);
    CHECK(d.targetY == 50 * 18 + 18 - 180 && d.scrollX == 150 * 8 + 8 - 400);                       // brought to the bottom right edge
    d.setCursor({0, 0});
    ui::revealCursor(d, 180, 400, 18, 8);
    CHECK(d.targetY == 0 && d.scrollX == 0);
}

}  // namespace

void runCodeViewTests() {
    FontAtlas font;
    if (!font.load()) return;
    font.setSizes(15, 14);
    testCodeView(font);
    testMinimap(font);
    testEditing();
    testCaretAnimator();
    testEditorKey();
    testReveal();
}
