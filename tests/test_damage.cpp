// SPDX-License-Identifier: MIT
// Tests for darksister.damage and partial rendering: whatever changes between two frames, redrawing only the reported rectangles gives
// exactly the bytes a full redraw gives (the property that makes partial redraw safe), and small changes give small rectangles.
import std;
import darksister.damage;
import darksister.draw;
import darksister.font;
import darksister.geometry;
import darksister.raster;
#include "check.hpp"

using namespace darksister;

namespace {

struct Scene {
    struct Item { float x, y, w, h; std::uint32_t rgb; float radius; bool ring; };
    std::vector<Item> items;
    DrawList build(FontAtlas& font) const {
        DrawList dl;
        for (const Item& it : items) {
            if (it.ring) dl.ring(font, it.x, it.y, it.w, it.h, Color::rgb(it.rgb, 200), it.radius, 2);
            else dl.rect(font, it.x, it.y, it.w, it.h, Color::rgb(it.rgb, 220), it.radius);
        }
        return dl;
    }
};

Scene randomScene(std::mt19937& rng, int w, int h) {
    Scene s;
    std::uniform_real_distribution<float> px(0, 1);
    const int n = 20 + static_cast<int>(rng() % 40);
    for (int i = 0; i < n; ++i)
        s.items.push_back({px(rng) * static_cast<float>(w - 20), px(rng) * static_cast<float>(h - 20), 5 + px(rng) * 60, 5 + px(rng) * 40,
                           static_cast<std::uint32_t>(rng() & 0xFFFFFF), (rng() % 3 == 0) ? px(rng) * 6 : 0.0f, rng() % 7 == 0});
    return s;
}

}  // namespace

void runDamageTests() {
    FontAtlas font;
    constexpr int W = 200, H = 140;
    const Color clear = Color::rgb(0x101820);

    // the first frame and anything that changes the whole picture is reported whole
    {
        DamageTracker t;
        Scene a = randomScene(*std::make_unique<std::mt19937>(1), W, H);
        const DrawList dl = a.build(font);
        CHECK(t.update(dl, clear, W, H).full);
        CHECK(t.update(dl, clear, W, H).empty());                          // the same frame again: nothing
        CHECK(t.update(dl, Color::rgb(0x202020), W, H).full);               // another clear colour
        CHECK(t.update(dl, Color::rgb(0x202020), W + 1, H).full);          // another size
        CHECK(t.update(dl, Color::rgb(0x202020), W + 1, H, 7).full);       // another content version (a new glyph atlas)
        t.invalidate();
        CHECK(t.update(dl, Color::rgb(0x202020), W + 1, H, 7).full);       // invalidated
    }
    // one quad changes colour: its rectangle, and little else
    {
        DamageTracker t;
        Scene a;
        a.items = {{10, 10, 50, 30, 0xFF0000, 0, false}, {100, 80, 40, 40, 0x00FF00, 0, false}, {20, 100, 30, 20, 0x0000FF, 0, false}};
        t.update(a.build(font), clear, W, H);
        a.items[1].rgb = 0xFFFF00;
        const Damage d = t.update(a.build(font), clear, W, H);
        CHECK(!d.full && d.rects.size() == 1);
        if (d.rects.size() == 1) CHECK(d.rects[0].x0 <= 100 && d.rects[0].y0 <= 80 && d.rects[0].x1 >= 140 && d.rects[0].y1 >= 120 && d.rects[0].area() < 60 * 60);
    }
    // two far apart changes stay two rectangles
    {
        DamageTracker t;
        Scene a;
        a.items = {{5, 5, 10, 10, 0xFF0000, 0, false}, {180, 120, 10, 10, 0x00FF00, 0, false}, {80, 60, 20, 20, 0x333333, 0, false}};
        t.update(a.build(font), clear, W, H);
        a.items[0].rgb = 0x0000FF; a.items[1].rgb = 0x0000FF;
        const Damage d = t.update(a.build(font), clear, W, H);
        CHECK(!d.full && d.rects.size() == 2);
    }
    // the order of overlapping quads matters: swapping them is a change even though the set is the same
    {
        DamageTracker t;
        Scene a;
        a.items = {{10, 10, 40, 40, 0xFF0000, 0, false}, {30, 30, 40, 40, 0x00FF00, 0, false}};
        t.update(a.build(font), clear, W, H);
        std::swap(a.items[0], a.items[1]);
        const Damage d = t.update(a.build(font), clear, W, H);
        CHECK(!d.empty());
    }
    // insertions and removals in the middle of the list
    {
        DamageTracker t;
        Scene a;
        for (int i = 0; i < 30; ++i) a.items.push_back({static_cast<float>(i * 6), static_cast<float>((i % 5) * 20), 5, 15, static_cast<std::uint32_t>(0x100000 * (i % 15) + 0x3333), 0, false});
        t.update(a.build(font), clear, W, H);
        a.items.erase(a.items.begin() + 10);
        const Damage d = t.update(a.build(font), clear, W, H);
        CHECK(!d.full && d.rects.size() >= 1 && d.bounds(W, H).area() < 30 * 30);
    }
    // glass quads: any change is total (the blur reaches far)
    {
        DamageTracker t;
        FontAtlas f2;
        DrawList a, b;
        a.rect(f2, 0, 0, 50, 50, Color::rgb(0xFF0000)); a.glass(true); a.rect(f2, 100, 100, 50, 30, Color::rgb(0xFFFFFF, 80));
        b.rect(f2, 0, 0, 60, 50, Color::rgb(0xFF0000)); b.glass(true); b.rect(f2, 100, 100, 50, 30, Color::rgb(0xFFFFFF, 80));
        t.update(a, clear, W, H);
        CHECK(t.update(b, clear, W, H).full);
    }
    // the property: partial redraw == full redraw, over random scene changes (moved, recoloured, added, removed, reordered quads)
    {
        std::mt19937 rng(12345);
        int checked = 0, partial = 0;
        for (int round = 0; round < 60; ++round) {
            Scene s = randomScene(rng, W, H);
            DamageTracker t;
            SoftRenderer inc;                               // the incremental one keeps its frame between steps
            std::vector<std::uint8_t> incPx;
            for (int step = 0; step < 6; ++step) {
                if (step > 0) {                             // a few random edits
                    const int edits = 1 + static_cast<int>(rng() % 3);
                    for (int e = 0; e < edits && !s.items.empty(); ++e) {
                        const std::size_t i = rng() % s.items.size();
                        switch (rng() % 5) {
                            case 0: s.items[i].rgb = static_cast<std::uint32_t>(rng() & 0xFFFFFF); break;
                            case 1: s.items[i].x += static_cast<float>(static_cast<int>(rng() % 21) - 10); break;
                            case 2: s.items.erase(s.items.begin() + static_cast<std::ptrdiff_t>(i)); break;
                            case 3: s.items.insert(s.items.begin() + static_cast<std::ptrdiff_t>(rng() % (s.items.size() + 1)), randomScene(rng, W, H).items[0]); break;
                            default: if (s.items.size() > 1) std::swap(s.items[i], s.items[rng() % s.items.size()]); break;
                        }
                    }
                }
                const DrawList dl = s.build(font);
                const Damage d = t.update(dl, clear, W, H);
                if (d.full) inc.render(dl, font, clear, false, W, H, incPx);
                else if (!d.rects.empty()) { inc.renderRegions(dl, font, clear, false, W, H, incPx, d.rects); ++partial; }
                SoftRenderer whole;
                std::vector<std::uint8_t> ref;
                whole.render(dl, font, clear, false, W, H, ref);
                CHECK(incPx == ref);
                ++checked;
            }
        }
        CHECK(checked == 360 && partial > 50);
    }
}
