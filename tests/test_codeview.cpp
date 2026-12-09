// SPDX-License-Identifier: MIT
// Tests for darksister.codeview: a document drawn as an editor, with the program's hooks.
import std;
import darksister.draw;
import darksister.font;
import darksister.geometry;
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

}  // namespace

void runCodeViewTests() {
    FontAtlas font;
    if (!font.load()) return;
    font.setSizes(15, 14);
    testCodeView(font);
    testMinimap(font);
}
