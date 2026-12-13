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

void testTree(FontAtlas& font) {
    using Kind = ui::TreeKey::Kind;
    KeyEvent k;
    const ui::TreeRow folderOpen{.depth = 0, .branch = true, .expanded = true}, folderShut{.depth = 0, .branch = true}, file{.depth = 1};
    k.key = Key::Down;
    CHECK(ui::treeKey(k, 2, 5, &file).kind == Kind::Select && ui::treeKey(k, 2, 5, &file).index == 3);
    CHECK(ui::treeKey(k, 4, 5, &file).index == 4);                                  // stays on the last row
    k.key = Key::Up;
    CHECK(ui::treeKey(k, -1, 5, nullptr).index == 0 && ui::treeKey(k, 0, 5, &file).index == 0);
    k.key = Key::PageDown;
    CHECK(ui::treeKey(k, 1, 30, &file).index == 11);
    k.key = Key::Right;
    CHECK(ui::treeKey(k, 1, 5, &folderShut).kind == Kind::Expand);                  // opens a closed folder
    CHECK(ui::treeKey(k, 1, 5, &folderOpen).kind == Kind::Select && ui::treeKey(k, 1, 5, &folderOpen).index == 2);   // enters an open one
    CHECK(ui::treeKey(k, 1, 5, &file).kind == Kind::None);
    k.key = Key::Left;
    CHECK(ui::treeKey(k, 1, 5, &folderOpen).kind == Kind::Collapse);
    CHECK(ui::treeKey(k, 1, 5, &file).kind == Kind::Select && ui::treeKey(k, 1, 5, &file).parent);
    k.key = Key::Enter;
    CHECK(ui::treeKey(k, 3, 5, &file).kind == Kind::Activate && ui::treeKey(k, -1, 5, nullptr).kind == Kind::None);
    CHECK(ui::treeKey(k, 0, 0, nullptr).kind == Kind::None);                        // an empty tree

    ui::TreeView tv;
    tv.rowH = 20;
    const Rect list{0, 100, 200, 100};
    CHECK(tv.rowAt(list, 0, 10, 100, 50) == 0 && tv.rowAt(list, 0, 10, 139, 50) == 1 && tv.rowAt(list, 30, 10, 100, 50) == 1);
    CHECK(tv.rowAt(list, 0, 10, 99, 50) == -1 && tv.rowAt(list, 0, 300, 120, 50) == -1 && tv.rowAt(list, 0, 10, 120, 1) == -1);
    DrawList dl;
    const ui::Theme theme;
    ui::Painter p{dl, font, 1.0f, theme};
    std::vector<int> contentRows;
    const std::function<ui::TreeRow(int)> row = [&](int i) { return ui::TreeRow{.depth = i % 2, .branch = i % 2 == 0, .selected = i == 1}; };
    tv.draw(p, {0, 90, 200, 120}, list, 0, 3, row, [&](int i, const ui::TreeRow&, float, float) { contentRows.push_back(i); });
    CHECK(contentRows == std::vector<int>({0, 1, 2}));                              // only rows that exist
    const std::size_t small = dl.size();
    CHECK(small > 3);                                                               // selection, guide, arrows
    contentRows.clear();
    tv.draw(p, {0, 90, 200, 120}, list, 0, 40, row, [&](int i, const ui::TreeRow&, float, float) { contentRows.push_back(i); });
    CHECK(!contentRows.empty() && contentRows.front() == 0 && contentRows.back() <= 6);   // only the visible ones
}

void testTabs(FontAtlas& font) {
    DrawList dl;
    const ui::Theme theme;
    ui::Painter p{dl, font, 1.0f, theme};
    std::vector<ui::Tab> tabs(3);
    tabs[0] = {{10, 0, 100, 30}, {88, 0, 20, 30}, "a.cpp", 1, true, true};          // active
    tabs[1] = {{112, 0, 100, 30}, {190, 0, 20, 30}, "b.cpp", 1, true, false, false, true};   // modified: a dot
    tabs[2] = {{214, 0, 1, 30}, {}, "c", 1, true};                                   // too narrow: skipped
    int icons = 0, crosses = 0;
    std::vector<std::string> names;
    ui::drawTabs(p, {0, 0, 400, 30}, tabs, true, {}, [&](float, float, const std::string& n, float) { ++icons; names.push_back(n); },
                 [&](float, float, int, Color) { ++crosses; });
    CHECK(icons == 2 && names == std::vector<std::string>({"a.cpp", "b.cpp"}));
    CHECK(crosses == 1);                                                             // the active tab; the modified one shows a dot
    CHECK(dl.size() > 6);
    tabs[0].live = false;
    crosses = 0;
    ui::drawTabs(p, {0, 0, 400, 30}, tabs, false, {}, [](float, float, const std::string&, float) {}, [&](float, float, int, Color) { ++crosses; });
    CHECK(crosses == 0);                                                             // a ghost has no close button
}

void testTabBar() {
    ui::TabBar bar;
    int a = 0, b = 0, c = 0;
    auto natural = [](const std::string& n) { return 20.0f + 10.0f * static_cast<float>(n.size()); };
    const Rect strip{100, 50, 400, 30};
    std::vector<ui::TabBar::Item> tabs = {{&a, "aa"}, {&b, "bbbb"}};
    bar.sync(tabs, natural, true);
    bar.layout(strip, 1.0f, &a, true);
    CHECK(bar.placed.size() == 2 && bar.hits.size() == 2);
    CHECK(bar.placed[0].rect.x == 108 && bar.placed[0].rect.w == 40 && bar.placed[1].rect.x == 150 && bar.placed[1].rect.w == 60);   // 8 px in, 2 px gap
    CHECK(bar.placed[0].index == 0 && bar.placed[1].key == &b && bar.placed[0].alpha == 1);
    CHECK(bar.tabAt(120, 60) == 0 && bar.tabAt(160, 60) == 1 && bar.tabAt(120, 40) == -1 && bar.tabAt(490, 60) == -1);
    CHECK(bar.onClose(0, bar.hits[0].close.x + 1, 60) && !bar.onClose(0, 110, 60));
    // dragging: a tab dropped left of the second one's middle goes first
    CHECK(bar.dropIndex(120, -1) == 0 && bar.dropIndex(300, -1) == 2 && bar.dropIndex(300, 0) == 1);
    CHECK(bar.markerX(strip, 1.0f, 0, -1) == 108 && bar.markerX(strip, 1.0f, 1, -1) == bar.hits[0].tab.right() + 1);
    // a new tab grows in over time
    tabs.push_back({&c, "c"});
    bar.sync(tabs, natural, false);
    bar.layout(strip, 1.0f, &a, false);
    CHECK(bar.placed.size() == 3 && bar.placed[2].rect.w == 0);
    CHECK(bar.step(0.05f, false));
    bar.layout(strip, 1.0f, &a, false);
    CHECK(bar.placed[2].rect.w > 0 && bar.placed[2].rect.w < 30);
    for (int i = 0; i < 200; ++i) bar.step(0.05f, false);
    bar.layout(strip, 1.0f, &a, false);
    CHECK(bar.placed[2].rect.w == 30 && !bar.step(0.05f, false));
    // closing one leaves a ghost that shrinks away
    tabs.erase(tabs.begin() + 1);
    bar.sync(tabs, natural, false);
    bar.layout(strip, 1.0f, &a, false);
    CHECK(bar.placed.size() == 3 && bar.hits.size() == 2 && !bar.placed[1].live && bar.placed[1].index == -1 && bar.placed[2].index == 1);
    for (int i = 0; i < 400; ++i) bar.step(0.05f, false);
    bar.sync(tabs, natural, false);
    bar.layout(strip, 1.0f, &a, false);
    CHECK(bar.placed.size() == 2);                                              // the ghost is gone
    // too many tabs: they shrink to a minimum, then a window scrolls with the wheel
    std::vector<ui::TabBar::Item> many;
    std::vector<int> keys(12);
    for (int i = 0; i < 12; ++i) many.push_back({&keys[static_cast<std::size_t>(i)], "tab number " + std::to_string(i)});
    ui::TabBar crowd;
    crowd.sync(many, natural, true);
    crowd.layout(strip, 1.0f, &keys[0], true);
    CHECK(crowd.hits.size() == 12 && crowd.hits[0].tab.x >= 100 && crowd.hits[11].tab.x < -1000);   // the last ones are out of the window
    crowd.wheel(1);
    crowd.layout(strip, 1.0f, &keys[0], true);
    CHECK(crowd.hits[0].tab.x < -1000 && crowd.hits[1].tab.x >= 100);
}

}  // namespace

static void testCardGrid() {
    const auto g = ui::CardGrid::fit({10, 20, 500, 420}, 150, 1.0f, 40, 10);
    CHECK(g.cols == 3 && g.cardW == 160 && g.cardH == 200 && g.rows == 2);
    CHECK(g.cell(4, 0).x == 180 && g.cell(4, 0).y == 230);
    CHECK(g.cell(6, 0).w == 0 && g.cell(0, 1).w == 0 && g.cell(6, 1).y == 230);
    CHECK(g.maxFirst(10) == 2 && g.maxFirst(4) == 0);
    CHECK(g.reveal(9, 0) == 2 && g.reveal(0, 2) == 0 && g.reveal(4, 1) == 1);
    CHECK(g.move(1, 10, Key::Down) == 4 && g.move(1, 10, Key::Up) == 1 && g.move(7, 8, Key::Down) == 7 && g.move(5, 8, Key::Down) == 7);
    CHECK(g.move(0, 10, Key::Left) == 0 && g.move(3, 10, Key::End) == 9);
}

void runWidgetTests() {
    testCardGrid();
    testScrollThumb();
    testTabBar();
    FontAtlas font;
    if (!font.load()) return;   // no system fonts (headless CI): nothing to measure with
    font.setSizes(15, 14);
    testMenu(font);
    testFields(font);
    testTerminalView(font);
    testTree(font);
    testTabs(font);
}
