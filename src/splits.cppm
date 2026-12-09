// SPDX-License-Identifier: MIT
// darksister.splits - editor panes arranged in a tree of splits: each leaf holds the program's own pane object, each inner node
// splits its rectangle in two (side by side or stacked) at a ratio the user drags. The functions lay the tree out, find the
// divider under the pointer, split a leaf in a direction, drop empty leaves, and classify where a dragged tab would land.
export module darksister.splits;
import std;
import darksister.geometry;

export namespace darksister::ui {

// Where a dragged tab would go in a pane: onto its tab strip, into the middle (move the tab here), or into a new split at an edge.
enum class DropZone { None, Tabs, Center, Left, Right, Top, Bottom };

// The zone of the point (x, y) in a pane's body: the outer 28% on each side splits, the middle moves the tab.
DropZone dropZoneAt(const Rect& body, float x, float y);
// The area to highlight for a zone in `body`.
Rect dropZoneRect(const Rect& body, DropZone z, float scale);

template <class T>
struct SplitNode {
    std::unique_ptr<T> content;          // leaf: the program's pane
    bool sideBySide = true;              // inner node: children left | right (true) or top / bottom (false)
    float ratio = 0.5f;                  // the first child's share
    std::unique_ptr<SplitNode> a, b;
    Rect rect, gap;                      // set by layoutSplits: the node's area and the divider between its children
    bool isLeaf() const { return content != nullptr; }
};

template <class T> void collectLeaves(SplitNode<T>* n, std::vector<SplitNode<T>*>& out) {
    if (!n) return;
    if (n->isLeaf()) out.push_back(n);
    else { collectLeaves(n->a.get(), out); collectLeaves(n->b.get(), out); }
}
template <class T> void collectSplits(SplitNode<T>* n, std::vector<SplitNode<T>*>& out) {
    if (!n || n->isLeaf()) return;
    out.push_back(n);
    collectSplits(n->a.get(), out);
    collectSplits(n->b.get(), out);
}
template <class T> std::vector<SplitNode<T>*> leavesOf(SplitNode<T>* root) { std::vector<SplitNode<T>*> v; collectLeaves(root, v); return v; }
template <class T> std::vector<SplitNode<T>*> splitsOf(SplitNode<T>* root) { std::vector<SplitNode<T>*> v; collectSplits(root, v); return v; }

// Lays the tree out in `r` with `gap` between siblings. A child never gets less than 160 px (side by side) or 120 px (stacked), scaled.
template <class T> void layoutSplits(SplitNode<T>& n, const Rect& r, float gap, float scale) {
    n.rect = r;
    if (n.isLeaf()) return;
    if (n.sideBySide) {
        const float usable = std::max(0.0f, r.w - gap);
        n.ratio = std::clamp(n.ratio, std::min(0.5f, 160 * scale / std::max(1.0f, usable)), std::max(0.5f, 1.0f - 160 * scale / std::max(1.0f, usable)));
        const float wa = std::round(usable * n.ratio);
        n.gap = {r.x + wa, r.y, gap, r.h};
        layoutSplits(*n.a, {r.x, r.y, wa, r.h}, gap, scale);
        layoutSplits(*n.b, {r.x + wa + gap, r.y, usable - wa, r.h}, gap, scale);
    } else {
        const float usable = std::max(0.0f, r.h - gap);
        n.ratio = std::clamp(n.ratio, std::min(0.5f, 120 * scale / std::max(1.0f, usable)), std::max(0.5f, 1.0f - 120 * scale / std::max(1.0f, usable)));
        const float ha = std::round(usable * n.ratio);
        n.gap = {r.x, r.y + ha, r.w, gap};
        layoutSplits(*n.a, {r.x, r.y, r.w, ha}, gap, scale);
        layoutSplits(*n.b, {r.x, r.y + ha + gap, r.w, usable - ha}, gap, scale);
    }
}

// The inner node whose divider is under the point (a 3 px margin around it counts), or null.
template <class T> SplitNode<T>* gapAt(SplitNode<T>* root, float x, float y, float scale) {
    const float pad = 3 * scale;
    for (SplitNode<T>* n : splitsOf(root)) {
        Rect g = n->gap;
        g.x -= pad; g.y -= pad; g.w += 2 * pad; g.h += 2 * pad;
        if (g.contains(x, y)) return n;
    }
    return nullptr;
}

// While dragging a divider: moves the ratio so the divider follows the pointer.
template <class T> void dragGap(SplitNode<T>& n, float x, float y) {
    if (n.sideBySide) n.ratio = (x - n.rect.x - n.gap.w / 2) / std::max(1.0f, n.rect.w - n.gap.w);
    else n.ratio = (y - n.rect.y - n.gap.h / 2) / std::max(1.0f, n.rect.h - n.gap.h);
}

// Turns a leaf into an inner node: its old pane and `fresh` become the two children, `fresh` on the side of `z`. Ratio 0.5.
template <class T> void splitLeaf(SplitNode<T>& leaf, DropZone z, std::unique_ptr<T> fresh) {
    auto oldLeaf = std::make_unique<SplitNode<T>>();
    oldLeaf->content = std::move(leaf.content);
    auto newLeaf = std::make_unique<SplitNode<T>>();
    newLeaf->content = std::move(fresh);
    leaf.sideBySide = z == DropZone::Left || z == DropZone::Right;
    leaf.ratio = 0.5f;
    if (z == DropZone::Left || z == DropZone::Top) { leaf.a = std::move(newLeaf); leaf.b = std::move(oldLeaf); }
    else { leaf.a = std::move(oldLeaf); leaf.b = std::move(newLeaf); }
}

// Removes the leaves for which isEmpty(pane) is true and collapses the inner nodes that were left with one child. True when the
// whole subtree is empty (then `n` is left as it was: the caller decides what to do with an empty root).
template <class T, class Empty> bool pruneSplits(std::unique_ptr<SplitNode<T>>& n, Empty&& isEmpty) {
    if (n->isLeaf()) return isEmpty(*n->content);
    const bool ea = pruneSplits(n->a, isEmpty), eb = pruneSplits(n->b, isEmpty);
    if (ea && eb) return true;
    if (ea) { auto keep = std::move(n->b); n = std::move(keep); }
    else if (eb) { auto keep = std::move(n->a); n = std::move(keep); }
    return false;
}

}  // namespace darksister::ui
