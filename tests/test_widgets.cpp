// SPDX-License-Identifier: MIT
// Tests for darksister.widgets: scrollbar geometry, the popup menu, text-field helpers and the terminal view.
import std;
import darksister.draw;
import darksister.font;
import darksister.geometry;
import darksister.input;
import darksister.lineedit;
import darksister.terminal;
import darksister.widgets;
#include "check.hpp"

using namespace darksister;

namespace {

void testScrollThumb() {
    const Rect a = ui::scrollThumb(100, 5, 10, 200, 400, 0, 200, 24);
    CHECK(a.x == 100 && a.w == 5 && a.y == 10 && a.h == 100);                // half the extent is visible: half the track
    const Rect b = ui::scrollThumb(100, 5, 10, 200, 400, 200, 200, 24);
    CHECK(b.y + b.h == 210);                                                 // at the end the thumb touches the bottom
    const Rect c = ui::scrollThumb(100, 5, 10, 200, 400, 900, 200, 24);
    CHECK(c.y == b.y);                                                       // scrolled too far: still inside the track
    CHECK(ui::scrollThumb(0, 5, 0, 100, 100000, 0, 99900, 24).h == 24);       // never thinner than minH
}

void testMenu(FontAtlas& font) {
    DrawList dl;
    const ui::Theme theme;
    ui::Painter p{dl, font, 1.0f, theme};
    ui::Menu m;
    m.open = true;
    m.items = {{"Open", "Enter", 1}, {"", "", 0, true, true}, {"Paste", "Ctrl+V", 2, false}, {"Delete", "Del", 3, true, false, true}};
    m.place(p, 50, 60, 800, 600);
    CHECK(m.rect.x == 50 && m.rect.y == 60 && m.rect.w > p.width("Delete") && m.itemH > 0 && m.sepH > 0);
    CHECK(m.rect.h == 12 + 3 * m.itemH + m.sepH);
    const float firstY = m.rect.y + 6 + m.itemH / 2;
    CHECK(m.itemAt(m.rect.x + 10, firstY, 1) == 0);
    CHECK(m.itemAt(m.rect.x + 10, firstY + m.itemH / 2 + m.sepH / 2, 1) == -1);   // the separator
    CHECK(m.itemAt(m.rect.x - 1, firstY, 1) == -1);
    m.place(p, 790, 590, 800, 600);                                            // near the corner it moves inside the area
    CHECK(m.rect.right() <= 796 && m.rect.bottom() <= 596);
    KeyEvent down; down.key = Key::Down;
    CHECK(m.key(down) == ui::Menu::KeyResult::None && m.hover == 0);
    m.key(down);
    CHECK(m.hover == 3);                                                       // skips the separator and the disabled item
    m.key(down);
    CHECK(m.hover == 0);                                                       // wraps around
    KeyEvent enter; enter.key = Key::Enter;
    KeyEvent esc; esc.key = Key::Escape;
    CHECK(m.key(enter) == ui::Menu::KeyResult::Activate && m.key(esc) == ui::Menu::KeyResult::Close);
    m.draw(p);
    CHECK(dl.size() > 8);                                                      // panel, highlight, separator, labels
    const std::size_t before = dl.size();
    ui::tooltip(p, 10, 10, 800, "Run", "Shift+F10");
    CHECK(dl.size() > before);
}

void testFields(FontAtlas& font) {
    const std::string t = "hello world";
    CHECK(ui::caretFromX(font, t, -5) == 0);
    CHECK(ui::caretFromX(font, t, font.uiWidth("hello") + 0.4f) == 5);
    CHECK(ui::caretFromX(font, t, 1e6f) == t.size());
    CHECK(ui::caretFromX(font, "\xC3\xA9\xC3\xA9", font.uiWidth("\xC3\xA9") + 0.2f) == 2);   // never inside a UTF-8 sequence
    DrawList dl;
    const ui::Theme theme;
    ui::Painter p{dl, font, 1.0f, theme};
    LineEdit e;
    e.text = t;
    e.cur = 5;
    ui::fieldSelection(p, e, 0, 0, 500, 0, 20);
    CHECK(dl.size() == 0);                                                     // nothing selected: nothing drawn
    e.anchor = 0;
    ui::fieldSelection(p, e, 0, 0, 500, 0, 20);
    CHECK(dl.size() == 1);
}

void testTerminalView(FontAtlas& font) {
    Terminal term(10, 3);
    term.feed("ab\x1b[41mX\x1b[0m\x1b[4mu");
    const ui::Theme theme;
    const ui::TerminalStyle style;
    DrawList plain;
    ui::Painter p{plain, font, 1.0f, theme};
    ui::drawTerminal(p, term, 0, 0, 8, 16, 0, nullptr, ui::TerminalCursor::None, style);
    // glyphs a, b, X, u, the red background run and the underline
    CHECK(plain.size() == 6);
    DrawList selected;
    ui::Painter q{selected, font, 1.0f, theme};
    const ui::TerminalSelection sel{0, 1, 0, 0};                               // reversed ends are fine
    ui::drawTerminal(q, term, 0, 0, 8, 16, 0, &sel, ui::TerminalCursor::Outline, style);
    CHECK(selected.size() == plain.size() + 1 + 4);                            // one selection run, four cursor edges
}

}  // namespace

void runWidgetTests() {
    testScrollThumb();
    FontAtlas font;
    if (!font.load()) return;   // no system fonts (headless CI): nothing to measure with
    font.setSizes(15, 14);
    testMenu(font);
    testFields(font);
    testTerminalView(font);
}
