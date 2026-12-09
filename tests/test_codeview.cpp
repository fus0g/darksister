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

}  // namespace

void runCodeViewTests() {
    FontAtlas font;
    if (!font.load()) return;
    font.setSizes(15, 14);
    testCodeView(font);
}
