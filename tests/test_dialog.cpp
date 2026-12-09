// SPDX-License-Identifier: MIT
// Tests for darksister.dialog: the modal frame, hit regions and the controls.
import std;
import darksister.draw;
import darksister.font;
import darksister.geometry;
import darksister.lineedit;
import darksister.widgets;
import darksister.dialog;
#include "check.hpp"

using namespace darksister;

namespace {

void testHits() {
    ui::Hits h;
    h.add({0, 0, 100, 100}, ui::kPanelId);
    h.add({10, 10, 30, 20}, 7);
    CHECK(h.at(15, 15) == 7 && h.at(60, 60) == ui::kPanelId && h.at(200, 200) == -1);   // topmost wins
    CHECK(h.pointerMoved(15, 15) && h.hot(7) && !h.pointerMoved(16, 16));
    CHECK(h.rect(7).w == 30 && h.rect(99).w == 0);
    const auto a = h.press(15, 15), b = h.press(15, 15), c = h.press(60, 60);
    CHECK(a.id == 7 && !a.doubleClick && b.doubleClick && !c.doubleClick);               // second press on the same id
    h.clear();
    CHECK(h.at(15, 15) == -1);
}

void testControls(FontAtlas& font) {
    const ui::Theme theme;
    const ui::DialogStyle st;
    DrawList dl;
    ui::Painter p{dl, font, 1.0f, theme};
    ui::Hits hits;
    const Rect area{0, 0, 1000, 700};
    ui::dimBackdrop(p, st, area);
    const Rect panel = ui::modalPanel(hits, area, 1.0f, 840, 500);
    CHECK(panel.w == 840 && panel.h == 500 && panel.x == 80 && panel.y == 100);
    const Rect small = ui::modalPanel(hits, {0, 0, 500, 300}, 1.0f, 840, 500);
    CHECK(small.w == 440 && small.h == 220);                                           // kept off the edges
    hits.clear();
    ui::button(p, hits, st, {10, 10, 100, 30}, "OK", 1, true);
    ui::button(p, hits, st, {120, 10, 100, 30}, "Cancel", 2, false, 0xF0256);
    LineEdit t;
    t.text = "hello";
    t.cur = 5;
    ui::textField(p, hits, st, {10, 50, 200, 30}, t, true, 3, "name", true);
    ui::checkbox(p, hits, st, {10, 90, 200, 24}, true, "Git", 4);
    const float w1 = ui::chip(p, hits, st, 10, 130, "C++20", 5, true);
    ui::actionRow(p, hits, st, {10, 170, 300, 44}, "New", "Ctrl+N", 6, 0xF0EAB, true);
    CHECK(hits.at(20, 20) == 1 && hits.at(130, 20) == 2 && hits.at(20, 60) == 3 && hits.at(20, 100) == 4 && hits.at(20, 140) == 5 && hits.at(20, 190) == 6);
    CHECK(w1 > 34 && dl.size() > 40);
    DrawList empty;
    ui::Painter q{empty, font, 1.0f, theme};
    ui::Hits h2;
    ui::textField(q, h2, st, {10, 50, 200, 30}, LineEdit{}, false, 3, "placeholder", false);
    CHECK(empty.size() > 0);                                                           // the placeholder is drawn
    ui::splitPanel(q, st, {0, 0, 400, 300}, 100);
}

void testSettingsControls(FontAtlas& font) {
    const ui::Theme theme;
    const ui::DialogStyle st;
    DrawList dl;
    ui::Painter p{dl, font, 1.0f, theme};
    ui::Hits hits;
    ui::toggle(p, hits, st, {300, 10, 44, 24}, true, 1);
    ui::toggle(p, hits, st, {300, 50, 44, 24}, false, 2, false);                       // not live: drawn but not clickable
    CHECK(hits.at(310, 20) == 1 && hits.at(310, 60) == -1);
    const float left = ui::stepper(p, hits, st, 400, 100, 40, "12 px", 10, 11);
    CHECK(left == 400 - 2 * 28 - 70 && hits.at(390, 120) == 11 && hits.at(left + 5, 120) == 10);
    ui::flatIconButton(p, hits, st, {20, 200, 26, 26}, 0xF0450, 12);
    ui::sectionRow(p, hits, st, {20, 240, 200, 34}, "Editor", 13, true);
    CHECK(hits.at(30, 210) == 12 && hits.at(30, 250) == 13);
    hits.hover = 13;
    const std::size_t before = dl.size();
    ui::sectionRow(p, hits, st, {20, 240, 200, 34}, "Editor", 13, false);
    CHECK(dl.size() > before);
}

}  // namespace

void runDialogTests() {
    testHits();
    FontAtlas font;
    if (!font.load()) return;
    font.setSizes(15, 14);
    testControls(font);
    testSettingsControls(font);
}
