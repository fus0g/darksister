// SPDX-License-Identifier: MIT
// Tests for text shaping (FontAtlas::shapeUi): kerning, mixed directions, font fallback, complex scripts and the cache. They use the
// fonts installed on the machine, and skip what no installed font can show.
import std;
import darksister.draw;
import darksister.font;
#include "check.hpp"

using namespace darksister;

namespace {

bool allFound(const ShapedText& t) { return !t.glyphs.empty() && std::ranges::all_of(t.glyphs, [](const ShapedGlyph& g) { return g.id != 0; }); }

}  // namespace

void runShapeTests() {
    FontAtlas font;
    if (!font.load()) return;   // no fonts at all (headless CI image): nothing to shape with
    font.setSizes(16, 14);

    {   // Latin: one glyph per letter, a width that is the sum of the advances, kerning at most narrows it
        const ShapedText& t = font.shapeUi("Hello");
        CHECK(t.glyphs.size() == 5 && t.width > 20 && t.glyphs[0].x == 0 && t.glyphs[4].x > t.glyphs[0].x);
        CHECK(std::ranges::is_sorted(t.glyphs, {}, &ShapedGlyph::x));
        CHECK(font.uiWidth("AV") <= font.uiWidth("A") + font.uiWidth("V") + 0.01f);
        CHECK(font.uiWidth("") == 0 && font.shapeUi("").glyphs.empty());
        CHECK(font.uiWidth("\t\x01") == 0);   // controls are not drawn
    }
    {   // the cache hands back the same object until the sizes change
        const ShapedText* a = &font.shapeUi("cached text");
        const ShapedText* b = &font.shapeUi("cached text");
        CHECK(a == b);
        const float w = font.uiWidth("cached text");
        font.setSizes(32, 28);
        CHECK(font.uiWidth("cached text") > w * 1.5f);   // twice the size, about twice the width
        font.setSizes(16, 14);
    }
    {   // Hebrew inside English: the Hebrew letters are displayed right to left (their clusters run backwards as x grows)
        const ShapedText& t = font.shapeUi("ab \xD7\x90\xD7\x91\xD7\x92 cd");   // ab אבג cd
        if (allFound(t)) {
            std::vector<std::uint32_t> clusters;
            for (const ShapedGlyph& g : t.glyphs) if (g.cluster >= 3 && g.cluster <= 5) clusters.push_back(g.cluster);
            CHECK((clusters == std::vector<std::uint32_t>{5, 4, 3}));
            CHECK(t.glyphs.size() == 9 && t.glyphs.front().cluster == 0 && t.glyphs.back().cluster == 8);
        }
    }
    {   // Arabic: found in a system font when the UI font lacks it, joined into connected forms, right to left
        const ShapedText& t = font.shapeUi("\xD8\xA7\xD9\x84\xD8\xB9\xD8\xB1\xD8\xA8\xD9\x8A\xD8\xA9");   // العربية
        if (allFound(t)) {
            CHECK(t.width > 20 && t.glyphs.size() >= 5);
            CHECK(t.glyphs.front().cluster > t.glyphs.back().cluster);   // the first letter is on the right
        }
    }
    {   // Devanagari: conjuncts and vowel signs are reordered and merged, so there are fewer glyphs than code points
        const ShapedText& t = font.shapeUi("\xE0\xA4\xB9\xE0\xA4\xBF\xE0\xA4\xA8\xE0\xA5\x8D\xE0\xA4\xA6\xE0\xA5\x80");   // हिन्दी
        if (allFound(t)) CHECK(t.glyphs.size() < 6 && t.width > 10);
    }
    {   // nothing has this character: no crash, a missing-glyph box
        const ShapedText& t = font.shapeUi("a\xF4\x8F\xBF\xBD" "b");
        CHECK(t.glyphs.size() == 3);
    }
    {   // glyphs can be drawn: the atlas gets a bitmap for each shaped glyph of ordinary text
        const ShapedText& t = font.shapeUi("Hi");
        const Glyph& g = font.uiShapedGlyph(t.glyphs[0].face, t.glyphs[0].id);
        CHECK(!g.empty && g.w > 0 && g.h > 0);
        DrawList dl;
        const float end = dl.uiText(font, 10, 10, "Hi", Color::rgb(0xffffff));
        CHECK(dl.size() == 2 && end > 10);
        CHECK(dl.uiText(font, 0, 0, "A long line that will not fit", Color::rgb(0xffffff), 30) < 31);   // clipped at maxX
    }
    {   // ellipsizing keeps whole characters and fits
        const std::string cut = font.uiEllipsize("A very long label that does not fit", 90);
        CHECK(cut.ends_with("\xE2\x80\xA6") && font.uiWidth(cut) <= 90.5f && cut.size() > 3);
        CHECK(font.uiEllipsize("short", 200) == "short");
        CHECK(font.uiEllipsize("h\xC3\xA9llo w\xC3\xB6rld again and again", 60).ends_with("\xE2\x80\xA6"));   // never cuts a UTF-8 sequence in half
    }
}
