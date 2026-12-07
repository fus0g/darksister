// SPDX-License-Identifier: MIT
// Tests for the UI framework: the line editor model, the icon toolkit, drawing and fonts.
import std;
import darksister.draw;
import darksister.font;
import darksister.geometry;
import darksister.icons;
import darksister.input;
import darksister.lineedit;
#include "check.hpp"

using namespace darksister;

static void testIconToolkit() {
    using namespace icon_detail;
    // A rounded rect fills most of the grid; its corners and an empty layer stay clear.
    std::array<std::uint8_t, 18 * 18> px{};
    rasterize({rr(8, 8, 7, 7, 2)}, 18, px.data());
    CHECK(px[9 * 18 + 9] == 255);   // centre fully covered
    CHECK(px[0] < 40);              // rounded corner nearly empty
    int edge = 0;
    for (auto v : px) edge += (v > 0 && v < 255);
    CHECK(edge > 20);               // anti-aliased edge pixels exist
    // Subtraction: a hole in the middle.
    rasterize({rr(8, 8, 7, 7, 1), circ(8, 8, 3, true)}, 18, px.data());
    CHECK(px[9 * 18 + 9] == 0 && px[2 * 18 + 2] == 255);
    // A drawn icon reaches the atlas once and is cached for the next frame.
    FontAtlas atlas;
    if (atlas.load()) {
        DrawList dl;
        Icons::chevron(dl, atlas, 0, 0, 12, true, Color::rgb(0xffffff));
        const std::size_t one = dl.size();
        CHECK(one >= 1);
        Icons::chevron(dl, atlas, 0, 0, 12, true, Color::rgb(0xffffff));
        CHECK(dl.size() == 2 * one);
        Icons::layer(dl, atlas, 900, 0, 16, 0, 0, Color::rgb(0xffffff), [] { return Layer{rr(8, 8, 6, 6, 2)}; });
        CHECK(dl.size() == 2 * one + 1);
    }
}

static void testDrawList() {
    FontAtlas atlas;
    if (!atlas.load()) return;   // no system fonts (headless CI): nothing to measure with
    DrawList dl;
    dl.rect(atlas, 0, 0, 10, 10, Color::rgb(0xff0000));
    dl.rect(atlas, 0, 0, 0, 10, Color::rgb(0xff0000));      // empty: not drawn
    dl.rect(atlas, 0, 0, 10, 10, Color::rgb(0xff0000, 0));  // transparent: not drawn
    CHECK(dl.size() == 1);
    dl.glass(true);
    dl.rect(atlas, 1, 1, 5, 5, Color::rgb(0x000000, 128));
    CHECK(dl.segs().size() == 1 && dl.segs()[0].mode == DrawList::Mode::Glass && dl.segs()[0].at == 1);
    dl.clear();
    CHECK(dl.size() == 0 && dl.segs().empty());
    atlas.setSizes(14, 13);
    const float x = dl.text(atlas, 0, 0, "abc", Color::rgb(0xffffff));
    CHECK(x > 0 && dl.size() >= 3);
    const Color a = Color::rgb(0x000000), b = Color::rgb(0xffffff);
    CHECK(a.mix(b, 0.5f).r > 120 && a.mix(b, 0.5f).r < 135 && Color::rgb(0x112233).packed() != 0);
    const Rect r{10, 20, 30, 40};
    CHECK(r.contains(10, 20) && !r.contains(40, 20) && r.right() == 40 && r.bottom() == 60);
}

static void testLineEdit() {
    LineEdit t;
    std::string clip;
    auto press = [&](Key key, char32_t ch = 0, bool ctrl = false, bool shift = false, std::string text = {}) {
        KeyEvent e;
        e.key = key; e.ch = ch; e.ctrl = ctrl; e.shift = shift; e.text = std::move(text);
        return t.key(e, [&] { return clip; }, [&](const std::string& c) { clip = c; });
    };
    auto type = [&](std::string s) { for (char c : s) press(Key::Char, static_cast<char32_t>(c), false, false, std::string(1, c)); };
    auto ctrl = [&](char c, bool shift = false) { return press(Key::Char, static_cast<char32_t>(c), true, shift); };

    type("my-project name");
    CHECK(t.text == "my-project name" && t.cur == 15 && !t.hasSelection());
    press(Key::Left, 0, false, true);
    press(Key::Left, 0, false, true);
    CHECK(t.selected() == "me");
    press(Key::Home, 0, false, true);
    CHECK(t.selected() == "my-project name");
    press(Key::Left);                                  // collapses to the start of the selection
    CHECK(!t.hasSelection() && t.cur == 0);
    press(Key::Right, 0, true, false);
    CHECK(t.cur == 2);                                  // word right stops at punctuation
    press(Key::End);
    press(Key::Left, 0, true, true);
    CHECK(t.selected() == "name");
    type("x");
    CHECK(t.text == "my-project x");                  // typing replaces the selection
    press(Key::Backspace, 0, true);
    CHECK(t.text == "my-project ");
    CHECK(ctrl('a') && t.selected() == "my-project ");
    CHECK(ctrl('c') && clip == "my-project ");
    CHECK(ctrl('x') && t.text.empty());
    CHECK(ctrl('v') && ctrl('v') && t.text == "my-project my-project ");
    CHECK(ctrl('z') && t.text == "my-project ");
    CHECK(ctrl('y') && t.text == "my-project my-project ");
    CHECK(ctrl('z') && ctrl('z') && t.text.empty());
    CHECK(!ctrl('c'));                                  // nothing selected: not consumed
    CHECK(!ctrl('s') && !LineEdit::wants({Key::Enter}));
    t.set("héllo wörld");
    press(Key::Home);
    press(Key::Right, 0, false, true);
    press(Key::Right, 0, false, true);
    CHECK(t.selected() == "hé");                       // whole UTF-8 characters
    press(Key::Delete);
    CHECK(t.text == "llo wörld");
    t.selectWordAt(6);
    CHECK(t.selected() == "wörld");
    clip = "two\nlines";
    CHECK(ctrl('v') && t.text == "llo two");          // only the first line is pasted
    type("ab");
    CHECK(ctrl('z') && t.text == "llo two");           // a typed run undoes as one step
}


static void testScale() {
    CHECK(physical(900, 1.0f) == 900 && physical(900, 2.0f) == 1800);
    CHECK(physical(900, 1.25f) == 1125 && physical(901, 1.25f) == 1126);   // round(1126.25)
    CHECK(physical(1280, 1.5f) == 1920 && physical(333, 1.5f) == 500);     // round(499.5) rounds up
    CHECK(physical(800, 1.75f) == 1400 && physical(3, 1.25f) == 4);
    CHECK(physical(10.0f, 1.25f) == 13.0f && physical(1.0f, 1.5f) == 2.0f);
}

void runUiTests() {
    testScale();
    testLineEdit();
    testIconToolkit();
    testDrawList();
}
