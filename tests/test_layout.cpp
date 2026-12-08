// SPDX-License-Identifier: MIT
// Tests for darksister.layout: the flex algorithm on cases worked out by hand, and the caching.
import std;
import darksister.geometry;
import darksister.layout;
#include "check.hpp"

using namespace darksister;
using namespace darksister::layout;

namespace {
bool near(float a, float b) { return std::fabs(a - b) < 0.01f; }
bool is(const Rect& r, float x, float y, float w, float h) { return near(r.x, x) && near(r.y, y) && near(r.w, w) && near(r.h, h); }
Style box(float w, float h) { Style s; s.width = Length::px(w); s.height = Length::px(h); return s; }
}  // namespace

void runLayoutTests() {
    // a row: fixed items, the stretch default across
    {
        Tree t;
        Style rs; rs.columnGap = 10;
        const NodeId root = t.add(rs);
        Style a; a.width = Length::px(100);
        const NodeId n1 = t.add(a, root), n2 = t.add(a, root);
        t.compute(root, 500, 80);
        CHECK(is(t.rect(n1), 0, 0, 100, 80));
        CHECK(is(t.rect(n2), 110, 0, 100, 80));
    }
    // grow shares the free space by the factors
    {
        Tree t;
        const NodeId root = t.add();
        Style a = box(100, 30); a.grow = 1;
        Style b = box(100, 30); b.grow = 3;
        const NodeId n1 = t.add(a, root), n2 = t.add(b, root);
        t.compute(root, 600, 50);
        CHECK(is(t.rect(n1), 0, 0, 200, 30));    // 100 + 400 * 1/4
        CHECK(is(t.rect(n2), 200, 0, 400, 30));  // 100 + 400 * 3/4
    }
    // shrink: in proportion to the base sizes
    {
        Tree t;
        const NodeId root = t.add();
        Style a = box(300, 10), b = box(100, 10);
        const NodeId n1 = t.add(a, root), n2 = t.add(b, root);
        t.compute(root, 200, 10);   // 400 wanted, 200 available: lose 200 * 3/4 and 200 * 1/4
        CHECK(is(t.rect(n1), 0, 0, 150, 10));
        CHECK(is(t.rect(n2), 150, 0, 50, 10));
    }
    // a max size caps growth and the rest goes to the others
    {
        Tree t;
        const NodeId root = t.add();
        Style a = box(0, 10); a.grow = 1; a.maxWidth = 50;
        Style b = box(0, 10); b.grow = 1;
        const NodeId n1 = t.add(a, root), n2 = t.add(b, root);
        t.compute(root, 300, 10);
        CHECK(is(t.rect(n1), 0, 0, 50, 10));
        CHECK(is(t.rect(n2), 50, 0, 250, 10));
    }
    // a column with padding, margin and gap; a sidebar layout
    {
        Tree t;
        Style cs; cs.direction = Direction::Column; cs.padding = Edges::all(10); cs.rowGap = 5;
        const NodeId root = t.add(cs);
        Style a = box(50, 20); a.margin = Edges::xy(4, 0);
        Style b; b.grow = 1;   // fills what is left, stretched across
        const NodeId n1 = t.add(a, root), n2 = t.add(b, root);
        t.compute(root, 200, 100);
        CHECK(is(t.rect(n1), 14, 10, 50, 20));
        CHECK(is(t.rect(n2), 10, 35, 180, 55));   // 100 - 20 padding - 20 - 5 gap
    }
    // justify and align
    {
        Tree t;
        Style rs; rs.justify = Justify::SpaceBetween; rs.alignItems = Align::Center;
        const NodeId root = t.add(rs);
        const NodeId n1 = t.add(box(20, 10), root), n2 = t.add(box(20, 30), root), n3 = t.add(box(20, 10), root);
        t.compute(root, 100, 50);
        CHECK(is(t.rect(n1), 0, 20, 20, 10));
        CHECK(is(t.rect(n2), 40, 10, 20, 30));
        CHECK(is(t.rect(n3), 80, 20, 20, 10));
        Style c = rs; c.justify = Justify::Center; c.alignItems = Align::End;
        t.setStyle(root, c);
        t.compute(root, 100, 50);
        CHECK(is(t.rect(n1), 20, 40, 20, 10));   // 40 free, all at the start; at the bottom
        Style e = rs; e.justify = Justify::SpaceEvenly; e.alignItems = Align::Start;
        t.setStyle(root, e);
        t.compute(root, 100, 50);
        CHECK(is(t.rect(n1), 10, 0, 20, 10));   // 40 free in 4 gaps of 10
        CHECK(is(t.rect(n2), 40, 0, 20, 30));
    }
    // wrapping
    {
        Tree t;
        Style rs; rs.wrap = true; rs.columnGap = 10; rs.rowGap = 6; rs.alignItems = Align::Start;
        const NodeId root = t.add(rs);
        const NodeId n1 = t.add(box(60, 20), root), n2 = t.add(box(60, 30), root), n3 = t.add(box(60, 10), root);
        t.compute(root, 150, 200);
        CHECK(is(t.rect(n1), 0, 0, 60, 20));
        CHECK(is(t.rect(n2), 70, 0, 60, 30));
        CHECK(is(t.rect(n3), 0, 36, 60, 10));   // the second line starts below the tallest of the first (30) and a gap of 6
    }
    // percentages, min sizes, auto-sized containers
    {
        Tree t;
        const NodeId root = t.add();
        Style a; a.width = Length::percent(25); a.minWidth = 120;
        const NodeId n1 = t.add(a, root);
        Style inner; inner.direction = Direction::Column; inner.padding = Edges::all(5);
        const NodeId n2 = t.add(inner, root);   // sized by its children: 40 wide, 2 * 12 + 4 gap... below
        t.add(box(30, 12), n2);
        t.add(box(40, 12), n2);
        t.compute(root, 400, 100);
        CHECK(is(t.rect(n1), 0, 0, 120, 100));   // 25% of 400 is 100, the minimum is 120
        CHECK(near(t.rect(n2).w, 50) && near(t.rect(n2).x, 120));   // widest child 40 + 2 * 5
        CHECK(near(t.rect(n2).h, 100));   // stretched across
    }
    // text-like leaves: the width comes from the measure function, wrapping gives a taller box
    {
        Tree t;
        Style cs; cs.direction = Direction::Column;
        const NodeId root = t.add(cs);
        const NodeId text = t.add({}, root, [](float availW, float) {
            const float full = 200;   // 200 px of text on one line, lines 10 px high
            if (!std::isfinite(availW) || availW >= full) return Size{full, 10};
            const float lines = std::ceil(full / availW);
            return Size{availW, 10 * lines};
        });
        t.compute(root, 100, 500);
        CHECK(is(t.rect(text), 0, 0, 100, 20));   // wrapped into two lines at 100 px
        t.compute(root, 300, 500);
        CHECK(is(t.rect(text), 0, 0, 300, 10));   // no wrapping: the stretch keeps the full width
    }
    // absolute children sit in the parent's box and do not take part in the flow
    {
        Tree t;
        const NodeId root = t.add();
        const NodeId flow = t.add(box(50, 50), root);
        Style ab = box(20, 10); ab.position = Position::Absolute; ab.right = Length::px(5); ab.bottom = Length::px(7);
        const NodeId badge = t.add(ab, root);
        Style fill; fill.position = Position::Absolute; fill.left = Length::px(10); fill.right = Length::px(10); fill.top = Length::px(0); fill.height = Length::px(4);
        const NodeId bar = t.add(fill, root);
        t.compute(root, 200, 100);
        CHECK(is(t.rect(flow), 0, 0, 50, 50));
        CHECK(is(t.rect(badge), 175, 83, 20, 10));
        CHECK(is(t.rect(bar), 10, 0, 180, 4));
    }
    // absolute positions add up through nested boxes, and pixels() gives neighbours a shared edge
    {
        Tree t;
        Style p; p.padding = Edges::all(3);
        const NodeId root = t.add(p);
        const NodeId mid = t.add(p, root);
        const NodeId leaf = t.add(box(5, 5), mid);
        t.compute(root, 100, 100);
        CHECK(is(t.absolute(leaf), 6, 6, 5, 5));
        Tree u;
        const NodeId r = u.add();
        Style third; third.grow = 1;
        const NodeId a = u.add(third, r), b = u.add(third, r), c = u.add(third, r);
        u.compute(r, 100, 10);   // thirds of 100: 33.33 each
        const Rect ra = u.pixels(a), rb = u.pixels(b), rc = u.pixels(c);
        CHECK(near(ra.x + ra.w, rb.x) && near(rb.x + rb.w, rc.x) && near(rc.x + rc.w, 100));
    }
    // caching: nothing is measured again when nothing changed; a change redoes only its branch
    {
        Tree t;
        Style cs; cs.direction = Direction::Column;
        const NodeId root = t.add(cs);
        int calls1 = 0, calls2 = 0;
        const NodeId c1 = t.add({}, root, [&](float, float) { ++calls1; return Size{10, 10}; });
        const NodeId c2 = t.add({}, root, [&](float, float) { ++calls2; return Size{10, 10}; });
        t.compute(root, 100, 100);
        CHECK(calls1 > 0 && calls2 > 0);
        CHECK(!t.dirty(root) && !t.dirty(c1));
        calls1 = calls2 = 0;
        t.compute(root, 100, 100);
        CHECK(calls1 == 0 && calls2 == 0);   // clean and the same size: untouched
        t.markDirty(c1);
        CHECK(t.dirty(root) && t.dirty(c1) && !t.dirty(c2));
        t.compute(root, 100, 100);
        CHECK(calls1 > 0 && calls2 == 0);    // only the changed branch is measured again
        CHECK(!t.dirty(root));
        t.setStyle(c2, t.style(c2));         // setting the same style again is not a change
        CHECK(!t.dirty(root) && !t.dirty(c2));
        calls1 = 0;
        t.compute(root, 120, 100);           // another width: the leaves are measured again (text may wrap differently) and laid out
        CHECK(is(t.rect(c1), 0, 0, 120, 10));
        CHECK(calls2 > 0);
    }
    // removing a node frees its place and its parent is laid out again
    {
        Tree t;
        const NodeId root = t.add();
        const NodeId a = t.add(box(10, 10), root), b = t.add(box(10, 10), root);
        t.compute(root, 100, 10);
        CHECK(is(t.rect(b), 10, 0, 10, 10));
        t.remove(a);
        t.compute(root, 100, 10);
        CHECK(is(t.rect(b), 0, 0, 10, 10));
        CHECK(t.children(root).size() == 1);
    }
}
