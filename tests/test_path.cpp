// SPDX-License-Identifier: MIT
// Tests for darksister.path: the area of filled and stroked shapes (coverage adds up to geometry), the fill rules, caps and joins,
// and drawing a path through DrawList.
import std;
import darksister.draw;
import darksister.font;
import darksister.path;
import darksister.raster;
#include "check.hpp"

using namespace darksister;

namespace {

// The covered area of a mask, in pixels (coverage is 0..255 per pixel).
double area(const Mask& m) {
    double s = 0;
    for (std::uint8_t v : m.px) s += v;
    return s / 255.0;
}

bool near(double a, double b, double tol) { return std::abs(a - b) <= tol; }

}  // namespace

void runPathTests() {
    {   // a rectangle fills exactly its pixels
        Path p;
        p.rect(2, 3, 10, 6);
        const Mask m = rasterizeFill(p, FillRule::NonZero);
        CHECK(!m.empty() && near(area(m), 60, 0.3));
        // the mask's position is relative to the path's origin, with a pixel of margin for anti-aliasing
        CHECK(m.x <= 1 && m.y <= 2 && m.x + m.width >= 13 && m.y + m.height >= 10);
        const int cx = 5 - m.x, cy = 5 - m.y;
        CHECK(m.px[static_cast<std::size_t>(cy) * static_cast<std::size_t>(m.width) + static_cast<std::size_t>(cx)] == 255);
    }
    {   // a rectangle between pixels gets partial coverage at its edges, and the same total area
        Path p;
        p.rect(0.5, 0.5, 10, 6);
        CHECK(near(area(rasterizeFill(p, FillRule::NonZero)), 60, 0.3));
        CHECK(near(area(rasterizeFill(p, FillRule::NonZero, 0.25f, 0.75f)), 60, 0.3));   // a translation does not change the area
    }
    {   // a triangle, a circle and a rounded rectangle have their geometric areas
        Path tri;
        tri.moveTo(0, 0).lineTo(20, 0).lineTo(0, 20).close();
        CHECK(near(area(rasterizeFill(tri, FillRule::NonZero)), 200, 1.0));
        Path circle;
        circle.ellipse(15, 15, 10, 10);
        CHECK(near(area(rasterizeFill(circle, FillRule::NonZero)), std::numbers::pi * 100, 2.5));
        Path rr;
        rr.roundRect(0, 0, 40, 20, 6);
        CHECK(near(area(rasterizeFill(rr, FillRule::NonZero)), 40 * 20 - (4 - std::numbers::pi) * 36, 2.0));
        Path quad;
        quad.moveTo(0, 0).quadTo(10, 20, 20, 0).close();   // the region under a parabola: 2/3 of base * height of the control polygon
        CHECK(near(area(rasterizeFill(quad, FillRule::NonZero)), 2.0 / 3.0 * 20 * 10, 1.0));
    }
    {   // fill rules: a square with a same-direction square inside it: filled under non-zero, a hole under even-odd
        Path p;
        p.rect(0, 0, 20, 20).rect(5, 5, 10, 10);
        CHECK(near(area(rasterizeFill(p, FillRule::NonZero)), 400, 0.5));
        CHECK(near(area(rasterizeFill(p, FillRule::EvenOdd)), 300, 0.5));
        Path q;   // the inner square drawn the other way round is a hole under both rules
        q.rect(0, 0, 20, 20).moveTo(5, 5).lineTo(5, 15).lineTo(15, 15).lineTo(15, 5).close();
        CHECK(near(area(rasterizeFill(q, FillRule::NonZero)), 300, 0.5));
    }
    {   // strokes: width times length, and what caps and joins add
        Path line;
        line.moveTo(10, 10).lineTo(30, 10);
        StrokeStyle st;
        st.width = 4;
        CHECK(near(area(rasterizeStroke(line, st)), 80, 0.5));                                   // butt caps
        st.cap = LineCap::Square;
        CHECK(near(area(rasterizeStroke(line, st)), 96, 0.5));                                   // 2 more half-widths at each end: 2 * 2 * 4
        st.cap = LineCap::Round;
        CHECK(near(area(rasterizeStroke(line, st)), 80 + std::numbers::pi * 4, 1.0));            // two half discs of radius 2
        Path corner;
        corner.moveTo(0, 20).lineTo(0, 0).lineTo(20, 0);
        StrokeStyle miter;
        miter.width = 4;
        miter.join = LineJoin::Miter;
        const double mit = area(rasterizeStroke(corner, miter));
        miter.join = LineJoin::Bevel;
        const double bev = area(rasterizeStroke(corner, miter));
        miter.join = LineJoin::Round;
        const double rnd = area(rasterizeStroke(corner, miter));
        // two 20 x 4 bars share a 2 x 2 square: 80 + 80 - 4 = 156; the miter adds the outer 2 x 2 corner, the bevel half of it, the round join a quarter disc
        CHECK(near(mit, 160, 0.6) && near(bev, 158, 0.6) && near(rnd, 156 + std::numbers::pi, 0.8));
        CHECK(mit > rnd && rnd > bev);
        Path closed;
        closed.rect(0, 0, 20, 20);
        StrokeStyle thin;
        thin.width = 2;
        CHECK(near(area(rasterizeStroke(closed, thin)), 22 * 22 - 18 * 18, 1.0));               // a ring of width 2 centred on the edges: 22 x 22 outside, 18 x 18 inside
    }
    {   // a path drawn through DrawList lands where it should, and is cached: the second call adds a quad but does not re-rasterise
        FontAtlas font;
        if (font.load()) {
            font.setSizes(16, 14);
            Path circle;
            circle.ellipse(0, 0, 10, 10);
            DrawList dl;
            dl.fillPath(font, 20, 20, circle, Color{255, 255, 255, 255});
            dl.fillPath(font, 20, 20, circle, Color{255, 255, 255, 255});
            CHECK(dl.size() == 2);
            SoftRenderer sr;
            std::vector<std::uint8_t> px;
            sr.render(dl, font, Color{0, 0, 0, 255}, false, 40, 40, px);
            auto at = [&](int x, int y) { return px[(static_cast<std::size_t>(y) * 40 + static_cast<std::size_t>(x)) * 4]; };
            CHECK(at(20, 20) == 255 && at(14, 20) == 255 && at(20, 12) == 255);                // inside the circle
            CHECK(at(20, 6) == 0 && at(33, 20) == 0 && at(5, 5) == 0);                         // outside it
            DrawList dl2;
            StrokeStyle ring;
            ring.width = 3;
            dl2.strokePath(font, 20, 20, circle, ring, Color{255, 255, 255, 255});
            sr.render(dl2, font, Color{0, 0, 0, 255}, false, 40, 40, px);
            CHECK(at(30, 20) > 200 && at(20, 20) == 0 && at(10, 20) > 200);                    // only the outline
            dl2.fillPath(font, 5, 5, Path{}, Color{255, 255, 255, 255});
            CHECK(dl2.size() == 1);                                                            // an empty path draws nothing
        }
    }
    {   // the identity of a shape: equal paths hash equal, different ones do not
        Path a, b, c;
        a.rect(0, 0, 5, 5);
        b.rect(0, 0, 5, 5);
        c.rect(0, 0, 5, 6);
        CHECK(a.hash() == b.hash() && a.hash() != c.hash());
    }
}
