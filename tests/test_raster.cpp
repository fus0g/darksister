// SPDX-License-Identifier: MIT
// Tests for darksister.raster: what a frame looks like, checked pixel by pixel without a GPU or a window.
import std;
import darksister.draw;
import darksister.font;
import darksister.image;
import darksister.raster;
#include "check.hpp"

using namespace darksister;

namespace {

struct Frame {
    int w, h;
    std::vector<std::uint8_t> px;
    std::array<int, 4> at(int x, int y) const {
        const std::size_t o = (static_cast<std::size_t>(y) * static_cast<std::size_t>(w) + static_cast<std::size_t>(x)) * 4;
        return {px[o], px[o + 1], px[o + 2], px[o + 3]};
    }
};

Frame render(const DrawList& dl, FontAtlas& font, Color clear, bool translucent, int w, int h, ImageAtlas* pics = nullptr) {
    SoftRenderer r;
    r.setPictures(pics);
    Frame f{w, h, {}};
    r.render(dl, font, clear, translucent, w, h, f.px);
    return f;
}

bool near(const std::array<int, 4>& p, int r, int g, int b, int a, int tol = 1) {
    return std::abs(p[0] - r) <= tol && std::abs(p[1] - g) <= tol && std::abs(p[2] - b) <= tol && std::abs(p[3] - a) <= tol;
}

}  // namespace

void runRasterTests() {
    FontAtlas font;
    // The white block that plain rectangles sample lives in the atlas, which exists without any font file on disk.
    {   // clear colour: opaque, and translucent (premultiplied by the window's opacity)
        DrawList dl;
        Frame f = render(dl, font, Color{200, 100, 50, 128}, false, 4, 3);
        CHECK(f.px.size() == 4 * 3 * 4 && near(f.at(0, 0), 200, 100, 50, 255));
        f = render(dl, font, Color{200, 100, 50, 128}, true, 4, 3);
        CHECK(near(f.at(2, 1), 100, 50, 25, 128));
    }
    {   // rectangles: edges, and the "over" blend of a half transparent colour
        DrawList dl;
        dl.rect(font, 2, 2, 4, 3, Color{255, 255, 255, 255});
        dl.rect(font, 0, 0, 2, 2, Color{255, 255, 255, 128});
        Frame f = render(dl, font, Color{0, 0, 0, 255}, false, 8, 8);
        CHECK(near(f.at(2, 2), 255, 255, 255, 255) && near(f.at(5, 4), 255, 255, 255, 255));
        CHECK(near(f.at(6, 2), 0, 0, 0, 255) && near(f.at(2, 5), 0, 0, 0, 255) && near(f.at(1, 1), 0, 0, 0, 255) == false);
        CHECK(near(f.at(0, 0), 128, 128, 128, 255));                // 50% white over black
    }
    {   // rounded corners: the corner pixel is mostly empty, the centre solid; anti-aliased edge pixels exist
        DrawList dl;
        dl.rect(font, 0, 0, 40, 40, Color{255, 255, 255, 255}, 12);
        Frame f = render(dl, font, Color{0, 0, 0, 255}, false, 40, 40);
        CHECK(f.at(20, 20)[0] == 255 && f.at(0, 0)[0] < 20 && f.at(20, 0)[0] == 255);
        int partial = 0;
        for (int y = 0; y < 12; ++y) for (int x = 0; x < 12; ++x) { const int v = f.at(x, y)[0]; partial += v > 20 && v < 235; }
        CHECK(partial >= 4);
    }
    {   // a ring: the outline is drawn, the middle is not
        DrawList dl;
        dl.ring(font, 0, 0, 40, 40, Color{255, 0, 0, 255}, 8, 3);
        Frame f = render(dl, font, Color{0, 0, 0, 255}, false, 40, 40);
        CHECK(f.at(20, 1)[0] > 200 && f.at(1, 20)[0] > 200);        // on the outline
        CHECK(f.at(20, 20)[0] == 0 && f.at(20, 6)[0] == 0);         // inside
    }
    {   // a corner mask (negative radius): covers everything except the rounded box, so only the corners are painted
        DrawList dl;
        dl.rect(font, 0, 0, 60, 60, Color{255, 255, 255, 255});
        dl.rect(font, 0, 0, 60, 60, Color{0, 0, 255, 255}, -14);
        Frame f = render(dl, font, Color{0, 0, 0, 255}, false, 60, 60);
        CHECK(near(f.at(0, 0), 0, 0, 255, 255) && near(f.at(59, 59), 0, 0, 255, 255));   // the corners were masked
        CHECK(near(f.at(30, 30), 255, 255, 255, 255) && near(f.at(30, 1), 255, 255, 255, 255) && near(f.at(1, 30), 255, 255, 255, 255));   // the rest was not
    }
    {   // a large panel with an outline: the empty inside is skipped quickly but the result is the same as the exact maths
        DrawList dl;
        dl.ring(font, 0, 0, 200, 120, Color{255, 255, 0, 255}, 10, 2);
        Frame f = render(dl, font, Color{0, 0, 0, 255}, false, 200, 120);
        CHECK(f.at(100, 0)[0] > 200 && f.at(100, 119)[0] > 200 && f.at(0, 60)[0] > 200 && f.at(199, 60)[0] > 200);   // the four sides
        CHECK(f.at(100, 60)[0] == 0 && f.at(100, 10)[0] == 0 && f.at(20, 60)[0] == 0);                               // the inside
    }
    {   // Erase: carves the translucent frame back out around an opaque panel (colour towards the source, alpha towards the window's)
        DrawList dl;
        dl.rect(font, 0, 0, 8, 8, Color{255, 255, 255, 255});
        dl.erase(true);
        dl.rect(font, 2, 2, 4, 4, Color{40, 40, 40, 255});       // premultiplied colour, alpha 255
        dl.erase(false);
        Frame f = render(dl, font, Color{0, 0, 0, 100}, true, 8, 8);
        CHECK(near(f.at(3, 3), 40, 40, 40, 100));                   // the colour is replaced, the alpha is the window's 100
        CHECK(near(f.at(0, 0), 255, 255, 255, 255));
    }
    {   // glass: blurs what is behind it (a hard black/white edge becomes a gradient), and leaves the rest alone
        DrawList dl;
        dl.rect(font, 0, 0, 60, 80, Color{0, 0, 0, 255});
        dl.rect(font, 60, 0, 60, 80, Color{255, 255, 255, 255});
        dl.glass(true);
        dl.rect(font, 30, 20, 60, 40, Color{0, 0, 0, 1}, 6);        // (almost) no tint: pure blur; alpha 0 would not be drawn at all
        dl.glass(false);
        Frame f = render(dl, font, Color{0, 0, 0, 255}, false, 120, 80);
        const int mid = f.at(60, 40)[0], left = f.at(36, 40)[0], right = f.at(84, 40)[0];
        CHECK(mid > 90 && mid < 165);                               // the edge is now halfway
        CHECK(left < mid && right > mid && left > 5 && right < 250); // and a smooth ramp either side of it
        CHECK(f.at(5, 40)[0] == 0 && f.at(115, 40)[0] == 255);      // outside the glass nothing changed
    }
    {   // pictures: an image quad samples the picture atlas (premultiplied RGBA), with the quad colour as a tint
        ImageAtlas atlas;
        Image img;
        img.w = 4; img.h = 4;
        img.rgba.assign(4 * 4 * 4, 0);
        for (std::size_t i = 0; i < 16; ++i) { img.rgba[i * 4] = 0; img.rgba[i * 4 + 1] = 255; img.rgba[i * 4 + 2] = 0; img.rgba[i * 4 + 3] = 255; }   // opaque green
        const auto region = atlas.add(img);
        CHECK(region.has_value());
        if (region) {
            DrawList dl;
            dl.image(10, 10, 20, 20, region->u0, region->v0, region->u1, region->v1);
            Frame f = render(dl, font, Color{0, 0, 0, 255}, false, 40, 40, &atlas);
            CHECK(near(f.at(20, 20), 0, 255, 0, 255, 3) && near(f.at(5, 5), 0, 0, 0, 255));
        }
    }
    {   // determinism: the same list gives the same bytes
        DrawList dl;
        dl.rect(font, 3, 3, 30, 20, Color{10, 200, 90, 180}, 5);
        dl.ring(font, 1, 1, 36, 26, Color{255, 255, 255, 200}, 7, 2);
        Frame a = render(dl, font, Color{20, 22, 30, 255}, false, 40, 30), b = render(dl, font, Color{20, 22, 30, 255}, false, 40, 30);
        CHECK(a.px == b.px);
    }
    {   // text: glyphs from the atlas reach the frame (needs a system font; skipped without one)
        FontAtlas f2;
        if (f2.load()) {
            f2.setSizes(16, 14);
            DrawList dl;
            dl.uiText(f2, 4, 4, "Hi", Color{255, 255, 255, 255});
            Frame fr = render(dl, f2, Color{0, 0, 0, 255}, false, 60, 30);
            int lit = 0;
            for (std::size_t i = 0; i < fr.px.size(); i += 4) lit += fr.px[i] > 128;
            CHECK(lit > 10);
        }
    }
}
