// SPDX-License-Identifier: MIT
// Tests for darksister.splits: the split tree and the drop zones.
import std;
import darksister.geometry;
import darksister.splits;
#include "check.hpp"

using namespace darksister;

namespace {

struct Pane { int id = 0; bool empty = false; };
using Node = ui::SplitNode<Pane>;

std::unique_ptr<Node> leaf(int id, bool empty = false) {
    auto n = std::make_unique<Node>();
    n->content = std::make_unique<Pane>(Pane{id, empty});
    return n;
}

void testZones() {
    const Rect body{100, 100, 400, 300};
    CHECK(ui::dropZoneAt(body, 110, 250) == ui::DropZone::Left && ui::dropZoneAt(body, 490, 250) == ui::DropZone::Right);
    CHECK(ui::dropZoneAt(body, 300, 110) == ui::DropZone::Top && ui::dropZoneAt(body, 300, 390) == ui::DropZone::Bottom);
    CHECK(ui::dropZoneAt(body, 300, 250) == ui::DropZone::Center);
    CHECK(ui::dropZoneAt(body, 110, 110) == ui::DropZone::Left);                      // a corner: left wins over top
    const Rect l = ui::dropZoneRect(body, ui::DropZone::Left, 1), c = ui::dropZoneRect(body, ui::DropZone::Center, 2);
    CHECK(l.w == 200 && l.x == 100 && c.x == 112 && c.w == 376 && ui::dropZoneRect(body, ui::DropZone::None, 1).w == 0);
}

void testTree() {
    auto root = leaf(1);
    ui::splitLeaf(*root, ui::DropZone::Right, std::make_unique<Pane>(Pane{2}));
    CHECK(!root->isLeaf() && root->sideBySide && root->a->content->id == 1 && root->b->content->id == 2);
    ui::splitLeaf(*root->a, ui::DropZone::Top, std::make_unique<Pane>(Pane{3}));
    CHECK(!root->a->sideBySide && root->a->a->content->id == 3 && root->a->b->content->id == 1);   // the new one goes on top
    const auto lv = ui::leavesOf(root.get());
    CHECK(lv.size() == 3 && lv[0]->content->id == 3 && lv[1]->content->id == 1 && lv[2]->content->id == 2);
    CHECK(ui::splitsOf(root.get()).size() == 2);

    ui::layoutSplits(*root, {0, 0, 1000, 600}, 10, 1.0f);
    CHECK(root->gap.x == 495 && root->gap.w == 10 && root->gap.h == 600);              // 990 usable, half
    CHECK(root->b->rect.x == 505 && root->b->rect.w == 495);
    CHECK(root->a->rect.w == 495 && root->a->a->rect.h == 295 && root->a->b->rect.y == 305);
    CHECK(ui::gapAt(root.get(), 500, 300, 1.0f) == root.get());
    CHECK(ui::gapAt(root.get(), 492, 300, 1.0f) == root.get() && ui::gapAt(root.get(), 480, 100, 1.0f) == nullptr);   // 3 px margin
    CHECK(ui::gapAt(root.get(), 100, 300, 1.0f) == root->a.get());                     // the horizontal divider of the left half

    ui::dragGap(*root, 300, 0);
    CHECK(std::abs(root->ratio - (300 - 5) / 990.0f) < 1e-5f);
    ui::layoutSplits(*root, {0, 0, 1000, 600}, 10, 1.0f);
    CHECK(root->a->rect.w == 295);
    ui::dragGap(*root, -500, 0);
    ui::layoutSplits(*root, {0, 0, 1000, 600}, 10, 1.0f);
    CHECK(root->a->rect.w >= 160);                                                      // never squeezed below the minimum
    ui::dragGap(*root->a, 0, 595);
    ui::layoutSplits(*root, {0, 0, 1000, 600}, 10, 1.0f);
    CHECK(root->a->b->rect.h >= 120);
}

void testPrune() {
    auto root = leaf(1);
    ui::splitLeaf(*root, ui::DropZone::Right, std::make_unique<Pane>(Pane{2, true}));
    ui::splitLeaf(*root->a, ui::DropZone::Bottom, std::make_unique<Pane>(Pane{3, true}));
    const auto isEmpty = [](const Pane& p) { return p.empty; };
    CHECK(!ui::pruneSplits(root, isEmpty));
    CHECK(root->isLeaf() && root->content->id == 1);                                    // everything else was empty: collapsed to one leaf
    auto all = leaf(7, true);
    CHECK(ui::pruneSplits(all, isEmpty) && all->isLeaf());                              // an empty root is reported, not removed
    auto two = leaf(1);
    ui::splitLeaf(*two, ui::DropZone::Left, std::make_unique<Pane>(Pane{2}));
    CHECK(!ui::pruneSplits(two, isEmpty) && !two->isLeaf());                            // nothing empty: unchanged
}

}  // namespace

void runSplitTests() {
    testZones();
    testTree();
    testPrune();
}
