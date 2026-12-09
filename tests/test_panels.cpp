// SPDX-License-Identifier: MIT
// Tests for darksister.panels: row selection, the line view and the header band.
import std;
import darksister.draw;
import darksister.font;
import darksister.geometry;
import darksister.widgets;
import darksister.panels;
#include "check.hpp"

using namespace darksister;

namespace {

void testSelection() {
    ui::RowSel s;
    s.begin(2, 1, 3, 10, 10);
    CHECK(s.active && s.dragging && !s.moved && s.tab == 2 && s.ar == 1 && s.cc == 3);
    s.extend(1, 5, 11, 10, 1);
    CHECK(!s.moved);                                                  // a pixel is still a click
    s.extend(3, 2, 40, 10, 1);
    CHECK(s.moved && s.cr == 3 && s.ordered());
    const std::vector<std::string> rows = {"zero", "one one", "two", "three three", "four"};
    auto text = [&](int r) { return rows[static_cast<std::size_t>(r)]; };
    CHECK(ui::selectedRows(s, text, 5) == " one\ntwo\nth");            // from (1,3) to (3,2)
    ui::RowSel back = s;
    std::swap(back.ar, back.cr); std::swap(back.ac, back.cc);
    CHECK(!back.ordered() && ui::selectedRows(back, text, 5) == " one\ntwo\nth");   // either direction
    ui::RowSel one;
    one.begin(0, 1, 0, 0, 0);
    one.extend(1, 3, 50, 0, 1);
    CHECK(ui::selectedRows(one, text, 5) == "one");
    CHECK(ui::selectedRows(s, text, 2) == " one");                     // rows past the end are skipped
}

void testLogView(FontAtlas& font) {
    const ui::Theme theme;
    DrawList dl;
    ui::Painter p{dl, font, 1.0f, theme};
    ui::LogView v;
    CHECK(ui::LogView::maxScroll(100, 18, 180) == 1620 && ui::LogView::maxScroll(5, 18, 180) == 0);
    v.follow = true;
    v.update(100, 18, 180);
    CHECK(v.scroll == 1620);
    v.follow = false;
    v.scroll = 99999;
    v.update(100, 18, 180);
    CHECK(v.scroll == 1620);
    v.scroll = 36;
    const Rect body{0, 100, 400, 180};
    const std::vector<std::string> rows = {"a", "b", "c", "d", "e", "f", "g", "h", "i", "j", "k", "l", "m"};
    auto text = [&](int r) { return rows[static_cast<std::size_t>(r)]; };
    const auto [row, col] = v.posAt(body, 1.0f, 18, 8, 13, text, 14 + 8 * 1 + 1, 100 + 1);
    CHECK(row == 2 && col == 1);                                     // scrolled by two rows; one cell in
    CHECK(v.posAt(body, 1.0f, 18, 8, 13, text, 0, -500).first == 0 && v.posAt(body, 1.0f, 18, 8, 13, text, 0, 5000).first == 12);
    CHECK(v.posAt(body, 1.0f, 18, 8, 0, text, 0, 0) == std::pair(0, 0));
    int pre = 0, post = 0;
    ui::RowSel sel;
    sel.begin(0, 3, 0, 0, 0);
    sel.extend(4, 1, 99, 99, 1);
    const std::size_t before = dl.size();
    v.draw(p, body, 18, 8, 13, [&](int i) { return ui::LogLine{rows[static_cast<std::size_t>(i)], Color::rgb(0xffffff), i == 5}; }, 5, &sel, "none", ui::LogStyle{},
           [&](int, float, const std::string&) { ++pre; }, [&](int, float) { ++post; });
    CHECK(dl.size() > before + 8 && pre == post && pre >= 10);       // the visible rows only
    DrawList empty;
    ui::Painter q{empty, font, 1.0f, theme};
    ui::LogView().draw(q, body, 18, 8, 0, [](int) { return ui::LogLine{}; }, -1, nullptr, "Nothing here", ui::LogStyle{});
    CHECK(empty.size() > 0);                                         // just the hint
}

void testHeader(FontAtlas& font) {
    const ui::Theme theme;
    DrawList dl;
    ui::Painter p{dl, font, 1.0f, theme};
    std::vector<ui::HeaderTab> tabs;
    for (const char* t : {"Build", "Run", "Problems"}) tabs.push_back({t, Color::rgb(0x888888), Color::rgb(0xbbbbbb), Color::rgb(0xffffff), Color::rgb(0xc0272d)});
    const std::vector<ui::HeaderButton> buttons = {{"Clear", false, 6}, {"Copy all", true, 4}};
    int closeDrawn = 0;
    const auto lay = ui::drawPanelHeader(p, {0, 0, 800, 30}, Color::rgb(0x101114), tabs, 1, buttons, Color::rgb(0x888888), Color::rgb(0xffffff), Color::rgb(0x333333),
                                         Color::rgb(0x888888), [&](float, float, int, Color) { ++closeDrawn; }, 0, 0);
    CHECK(lay.tabs.size() == 3 && lay.buttons.size() == 2 && closeDrawn == 1);
    CHECK(lay.tabs[0].x == 8 && lay.tabs[1].x > lay.tabs[0].right() && lay.tabs[2].x > lay.tabs[1].right());
    CHECK(lay.close.right() == 800 - 8 && lay.buttons[0].right() == lay.close.x - 6 && lay.buttons[1].right() == lay.buttons[0].x - 4);   // right to left
    CHECK(lay.buttons[1].x > lay.tabs[2].right());
}

}  // namespace

void runPanelTests() {
    testSelection();
    FontAtlas font;
    if (!font.load()) return;
    font.setSizes(15, 14);
    testLogView(font);
    testHeader(font);
}
