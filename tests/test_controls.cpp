// SPDX-License-Identifier: MIT
// Tests for darksister.controls: pills, status row, list box, popup list and prompt bar.
import std;
import darksister.draw;
import darksister.font;
import darksister.geometry;
import darksister.input;
import darksister.lineedit;
import darksister.widgets;
import darksister.controls;
#include "check.hpp"

using namespace darksister;

namespace {

KeyEvent press(Key k) { KeyEvent e; e.key = k; return e; }

void testListBox() {
    ui::ListBox l;
    l.rowH = 20;
    l.topPad = 4;
    CHECK(l.maxScroll(10, 100) == 100 && l.maxScroll(3, 100) == 0);
    CHECK(l.rowAt(50, 55, 10) == -1 || l.rowAt(50, 55, 10) == 0);                     // inside the top padding
    CHECK(l.rowAt(50, 54, 10) == 0 && l.rowAt(50, 74, 10) == 1 && l.rowAt(50, 400, 10) == -1 && l.rowAt(50, 40, 10) == -1);
    l.scroll = 40;
    CHECK(l.rowAt(50, 54, 10) == 2 && l.rowY(50, 2) == 54);
    l.scroll = 0;
    l.sel = 0;
    CHECK(l.key(press(Key::Down), 10, 100) && l.sel == 1 && l.key(press(Key::End), 10, 100) && l.sel == 9);
    CHECK(l.scroll == 100);                                                            // the selected last row is in view
    CHECK(l.key(press(Key::Home), 10, 100) && l.sel == 0 && l.scroll == 0);
    CHECK(l.key(press(Key::PageDown), 10, 100) && l.sel == 4);
    CHECK(!l.key(press(Key::Tab), 10, 100) && !l.key(press(Key::Down), 0, 100));
    l.wheel(500, 10, 100);
    CHECK(l.scroll == 100);
    l.clamp(2, 100);
    CHECK(l.scroll == 0);
    int seen = 0, full = 0;
    l.scroll = 10;
    l.forRows(0, 60, 10, [&](int, float, bool f) { ++seen; if (f) ++full; });
    CHECK(seen >= 3 && full < seen);                                                   // partly visible rows are reported but not full
}

void testDrawing(FontAtlas& font) {
    const ui::Theme theme;
    DrawList dl;
    ui::Painter p{dl, font, 1.0f, theme};
    ui::pill(p, {0, 0, 40, 100});
    ui::centeredGlyph(p, {0, 0, 40, 40}, 16, 0xF0256, Color::rgb(0xffffff));
    ui::dot(p, 5, 5, 6, Color::rgb(0xff0000));
    const std::size_t base = dl.size();
    CHECK(base >= 4);
    ui::StatusRow row(p, {0, 0, 600, 24}, 580, 18);
    row.text("UTF-8", theme.dim);
    const float afterOne = row.x;
    row.text("LF", theme.dim);
    CHECK(afterOne < 580 - 18 && row.x < afterOne - 18);                               // each segment moves left by its width and the gap
    const float x0 = row.x;
    row.light(7, Color::rgb(0x00ff00), 6, 18);
    CHECK(row.x == x0 - 7 - 6 - 18);
    const float tight = row.textTight("main", theme.dim);
    CHECK(tight < x0);
    row.icon(0xF062C, 14, 4, theme.dim);
    CHECK(row.x == tight - 14 - 4 - 18);
}

void testPopup(FontAtlas& font) {
    const ui::Theme theme;
    DrawList dl;
    ui::Painter p{dl, font, 1.0f, theme};
    ui::PopupContent c;
    c.cell = 8;
    c.lineH = 18;
    for (int i = 0; i < 5; ++i) c.rows.push_back({0xF0256, Color::rgb(0xff8800), "item" + std::to_string(i), i % 2 ? "detail text" : ""});
    c.total = 12;
    c.first = 3;
    c.sel = 1;
    const auto m = ui::popupMetrics(p, c);
    CHECK(m.rowH == 22 && m.listH == 5 * 22 + 8 && m.footH == 0 && m.h == m.listH && m.iconW == 26);
    CHECK(m.w == 26 + (5 + 11 + 4) * 8 + 22);                                          // icon + longest label + longest detail + slack
    c.footLabel = "item1(int a, int b)";
    c.footDetail = "void";
    const auto m2 = ui::popupMetrics(p, c);
    CHECK(m2.footH == 28 && m2.h == m2.listH + 28 && m2.w >= m.w);
    c.maxWidth = 50;
    CHECK(ui::popupMetrics(p, c).w == 50);                                             // never wider than allowed
    const std::size_t before = dl.size();
    ui::drawPopup(p, {10, 10, m2.w, m2.h}, c, m2, ui::PopupStyle{});
    CHECK(dl.size() > before + 10);
    CHECK(ui::popupY(100, 18, 200, 500, 1.0f) == 120 && ui::popupY(400, 18, 200, 500, 1.0f) == 198);   // flips above near the bottom
}

void testPromptBar(FontAtlas& font) {
    const ui::Theme theme;
    DrawList dl;
    ui::Painter p{dl, font, 1.0f, theme};
    std::vector<ui::PromptField> fields(2);
    fields[0].label = "Find"; fields[0].text = "needle"; fields[0].cur = 6;
    fields[1].label = "Replace"; fields[1].text = "x"; fields[1].cur = 1;
    int trailed = 0;
    const auto inputs = ui::drawPromptBar(p, {0, 500, 800, 60}, 30, fields, 0, true, ui::PromptStyle{},
                                          [](int i) { return i == 0 ? 120.0f : 12.0f; }, [&](int, const Rect&) { ++trailed; });
    CHECK(inputs.size() == 2 && inputs[0].second == 0 && inputs[1].second == 1 && trailed == 2);
    CHECK(inputs[0].first.y == 500 && inputs[1].first.y == 530 && inputs[0].first.right() == 800 - 120 && inputs[1].first.right() == 800 - 12);
    CHECK(inputs[1].first.x > 16 && inputs[1].first.x > inputs[0].first.x);          // the longer label pushes the field right
}

void testTextFit(FontAtlas& font) {
    const ui::Theme theme;
    DrawList dl;
    ui::Painter p{dl, font, 1.0f, theme};
    const std::string text = "Download what Daemon can fetch, or use your package manager";
    const float full = p.width(text);
    CHECK(p.fit(text, full + 1) == text);
    const std::string cut = p.fit(text, full / 2);
    CHECK(cut.size() < text.size() && p.width(cut) <= full / 2 + 0.5f && cut != text);
    CHECK(p.fit(text, 0).empty());
    const auto lines = p.wrap(text, full / 2 + 20);
    CHECK(lines.size() >= 2);
    for (const auto& l : lines) CHECK(p.width(l) <= full / 2 + 20 + 0.5f);
    std::string joined;
    for (const auto& l : lines) joined += (joined.empty() ? "" : " ") + l;
    CHECK(joined == text);                                           // nothing lost, only broken at spaces
    CHECK(p.wrap("supercalifragilistic", 5).size() == 1);            // a long word stays whole
    CHECK(p.wrap("", 100).size() == 1 && p.wrap("a b", 1000).size() == 1);
}

void testPanelParts(FontAtlas& font) {
    const ui::Theme theme;
    DrawList dl;
    ui::Painter p{dl, font, 1.0f, theme};
    const auto tabs = ui::pillTabs(p, 10, 100, 30, {"Changes", "History", "Branches"}, 1, 24, 0, 0, Color::rgb(0xffffff), Color::rgb(0x888888));
    CHECK(tabs.size() == 3 && tabs[0].x == 10 && tabs[0].y == 105 && tabs[0].h == 20);
    CHECK(tabs[1].x == tabs[0].right() + 4 && tabs[2].x == tabs[1].right() + 4);
    float x = 50;
    ui::tintChip(p, x, 10, 24, "main", Color::rgb(0x4fb36d));
    CHECK(x > 50 + 14 + 6);
    const std::size_t before = dl.size();
    ui::countBadge(p, 300, 0, 26, "12", theme.dim);
    ui::iconAction(p, {10, 10, 20, 20}, 0xF0156, true, Color::rgb(0xffffff));
    ui::iconAction(p, {40, 10, 20, 20}, 0xF0156, false, Color::rgb(0xffffff));
    ui::toolButton(p, {10, 50, 90, 24}, 0xF0045, "Pull 2", false, false, theme.dim, theme.text);
    ui::toolButton(p, {110, 50, 30, 24}, 0xF0045, "Pull 2", true, true, theme.dim, theme.text);
    CHECK(dl.size() > before + 6);
}

}  // namespace

void runControlsTests() {
    testListBox();
    FontAtlas font;
    if (!font.load()) return;
    font.setSizes(15, 14);
    testDrawing(font);
    testPopup(font);
    testPromptBar(font);
    testPanelParts(font);
    testTextFit(font);
}
