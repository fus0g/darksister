// SPDX-License-Identifier: MIT
// layout - implementation of module darksister.layout.
module darksister.layout;
import std;

namespace darksister::layout {

namespace {

constexpr float kInf = std::numeric_limits<float>::infinity();
constexpr float kNaN = std::numeric_limits<float>::quiet_NaN();

bool definite(float v) { return std::isfinite(v); }

// A length against `ref` (the parent's size): NaN when it is auto, or a percentage of something unknown.
float resolve(const Length& l, float ref) {
    switch (l.kind) {
        case Length::Kind::Px: return l.value;
        case Length::Kind::Percent: return definite(ref) ? ref * l.value / 100.0f : kNaN;
        default: return kNaN;
    }
}

float clampTo(float v, float lo, float hi) { return std::max(lo, std::min(v, hi)); }

// max(0, v) that leaves an unknown (NaN) size unknown
float nonNegative(float v) { return std::isnan(v) ? v : std::max(0.0f, v); }

bool sameBits(float a, float b) { return std::bit_cast<std::uint32_t>(a) == std::bit_cast<std::uint32_t>(b); }

}  // namespace

struct Tree::Impl {
    struct Node {
        Style style;
        MeasureFn measure;
        NodeId parent = kNone;
        std::vector<NodeId> children;
        Rect rect;
        bool alive = true, dirty = true;
        float laidW = -1, laidH = -1;                   // the size the children were last laid out for
        struct Measured { bool valid = false; float availW = 0, availH = 0; Size size; };
        std::array<Measured, 4> measured;      // recent measurements (a node is asked for a few different sizes in one pass)
        std::size_t nextMeasured = 0;
    };
    std::vector<Node> nodes;
    std::vector<NodeId> free;

    Node& at(NodeId id) { return nodes[id]; }
    const Node& at(NodeId id) const { return nodes[id]; }
    bool inFlow(const Node& n) const { return n.alive && n.style.position == Position::Relative; }

    void invalidate(NodeId id) {
        for (; id != kNone; id = at(id).parent) {
            Node& n = at(id);
            n.dirty = true;
            for (auto& m : n.measured) m.valid = false;
        }
    }

    // ---- measuring: the size a node's border box takes when it has `availW` x `availH` to fit in (infinity: unlimited)
    Size measureBox(NodeId id, float availW, float availH) {
        Node& n = at(id);
        for (const auto& m : n.measured)
            if (m.valid && sameBits(m.availW, availW) && sameBits(m.availH, availH)) return m.size;
        const Style& s = n.style;
        const float padH = s.padding.horizontal(), padV = s.padding.vertical();
        float w = resolve(s.width, availW), h = resolve(s.height, availH);
        if (!std::isnan(w)) w = clampTo(w, s.minWidth, s.maxWidth);
        if (!std::isnan(h)) h = clampTo(h, s.minHeight, s.maxHeight);
        Size out{w, h};
        if (std::isnan(w) || std::isnan(h)) {
            Size content{0, 0};
            const bool leaf = std::ranges::none_of(n.children, [&](NodeId c) { return inFlow(at(c)); });
            if (leaf) {
                if (n.measure) content = n.measure(std::isnan(w) ? availW - padH : w - padH, std::isnan(h) ? availH - padV : h - padV);
            } else {
                // a container with no width of its own fills a limited space and sizes itself to its content in an unlimited one
                const float cw = !std::isnan(w) ? w - padH : (definite(availW) ? availW - padH : kNaN);
                const float ch = !std::isnan(h) ? h - padV : kNaN;
                content = flex(id, nonNegative(cw), nonNegative(ch), false);
            }
            if (std::isnan(w)) out.w = clampTo(content.w + padH, s.minWidth, s.maxWidth);
            if (std::isnan(h)) out.h = clampTo(content.h + padV, s.minHeight, s.maxHeight);
        }
        n.measured[n.nextMeasured] = {true, availW, availH, out};
        n.nextMeasured = (n.nextMeasured + 1) % n.measured.size();
        return out;
    }

    // ---- flex layout of the children of `id` inside a content box of `cw` x `ch` (NaN: sized by the content).
    // With `apply` the children's rectangles are set and they are laid out in turn. Returns the content size.
    struct Item {
        NodeId id = kNone;
        float base = 0, main = 0, minMain = 0, maxMain = kInf;
        float mStart = 0, mEnd = 0, cStart = 0, cEnd = 0;   // margins: along the main axis, across
        float cross = 0;
        bool frozen = false;
        Align align = Align::Stretch;
        bool stretchable = false;
    };

    Size flex(NodeId id, float cw, float ch, bool apply) {
        Node& container = at(id);
        const Style& cs = container.style;
        const bool row = cs.direction == Direction::Row;
        const float mainAvail = row ? cw : ch, crossAvail = row ? ch : cw;
        const float gapMain = row ? cs.columnGap : cs.rowGap, gapCross = row ? cs.rowGap : cs.columnGap;

        std::vector<Item> items;
        for (NodeId cid : container.children) {
            Node& c = at(cid);
            if (!inFlow(c)) continue;
            const Style& s = c.style;
            Item it;
            it.id = cid;
            it.mStart = row ? s.margin.left : s.margin.top;  it.mEnd = row ? s.margin.right : s.margin.bottom;
            it.cStart = row ? s.margin.top : s.margin.left;  it.cEnd = row ? s.margin.bottom : s.margin.right;
            it.minMain = row ? s.minWidth : s.minHeight;
            it.maxMain = row ? s.maxWidth : s.maxHeight;
            it.align = s.alignSelf.value_or(cs.alignItems);
            const float marginCross = it.cStart + it.cEnd;
            float basis = s.basis.isAuto() ? resolve(row ? s.width : s.height, mainAvail) : resolve(s.basis, mainAvail);
            if (std::isnan(basis)) {   // the content: unlimited room along the main axis (a row), or the container's width (a column)
                const float availW = row ? kInf : (definite(cw) ? std::max(0.0f, cw - marginCross) : kInf);
                const Size m = measureBox(cid, availW, kInf);
                basis = row ? m.w : m.h;
            }
            it.base = clampTo(basis, it.minMain, it.maxMain);
            it.main = it.base;
            const bool crossAuto = (row ? s.height : s.width).isAuto();
            it.stretchable = crossAuto && it.align == Align::Stretch;
            items.push_back(it);
        }

        // ---- lines
        std::vector<std::vector<std::size_t>> lines;
        if (!cs.wrap || !definite(mainAvail)) {
            lines.emplace_back();
            for (std::size_t i = 0; i < items.size(); ++i) lines.back().push_back(i);
        } else {
            float used = 0;
            lines.emplace_back();
            for (std::size_t i = 0; i < items.size(); ++i) {
                const float outer = items[i].base + items[i].mStart + items[i].mEnd;
                if (!lines.back().empty() && used + gapMain + outer > mainAvail) { lines.emplace_back(); used = 0; }
                used += (lines.back().empty() ? 0.0f : gapMain) + outer;
                lines.back().push_back(i);
            }
        }
        if (items.empty()) lines.clear();

        // ---- flexing: share out the free space of each line
        std::vector<float> lineMainUsed(lines.size(), 0.0f);
        for (std::size_t li = 0; li < lines.size(); ++li) {
            auto& line = lines[li];
            float fixed = gapMain * static_cast<float>(line.size() - 1);
            for (std::size_t i : line) fixed += items[i].mStart + items[i].mEnd;
            if (definite(mainAvail)) {
                for (std::size_t i : line) items[i].frozen = false;
                for (int pass = 0; pass < 32; ++pass) {   // CSS "resolve flexible lengths": freeze what hits a limit, share the rest again
                    float used = fixed, factors = 0;
                    for (std::size_t i : line) used += items[i].frozen ? items[i].main : items[i].base;
                    const float free = mainAvail - used;
                    const bool growing = free > 0;
                    for (std::size_t i : line) {
                        if (items[i].frozen) continue;
                        const Style& s = at(items[i].id).style;
                        factors += growing ? s.grow : s.shrink * items[i].base;
                    }
                    if (factors <= 0 || free == 0) { for (std::size_t i : line) if (!items[i].frozen) items[i].main = items[i].base; break; }
                    float violation = 0;
                    std::vector<float> tentative(line.size());
                    for (std::size_t k = 0; k < line.size(); ++k) {
                        Item& it = items[line[k]];
                        if (it.frozen) { tentative[k] = it.main; continue; }
                        const Style& s = at(it.id).style;
                        const float share = growing ? s.grow : s.shrink * it.base;
                        const float want = it.base + free * share / factors;
                        const float got = clampTo(want, it.minMain, it.maxMain);
                        violation += got - want;
                        tentative[k] = got;
                    }
                    for (std::size_t k = 0; k < line.size(); ++k)
                        if (!items[line[k]].frozen) items[line[k]].main = tentative[k];
                    bool any = false;
                    if (violation == 0) { for (std::size_t i : line) items[i].frozen = true; break; }
                    for (std::size_t k = 0; k < line.size(); ++k) {   // freeze the items whose clamp went the same way as the total violation
                        Item& it = items[line[k]];
                        if (it.frozen) continue;
                        const Style& s = at(it.id).style;
                        const float share = growing ? s.grow : s.shrink * it.base;
                        const float want = it.base + free * share / factors;
                        if ((violation > 0 && tentative[k] > want) || (violation < 0 && tentative[k] < want)) { it.frozen = true; any = true; }
                    }
                    if (!any) break;
                }
            }
            float used = fixed;
            for (std::size_t i : line) used += items[i].main;
            lineMainUsed[li] = used;
        }

        // ---- cross sizes
        std::vector<float> lineCross(lines.size(), 0.0f);
        for (std::size_t li = 0; li < lines.size(); ++li) {
            for (std::size_t i : lines[li]) {
                Item& it = items[i];
                const Style& s = at(it.id).style;
                float cross = resolve(row ? s.height : s.width, crossAvail);
                if (std::isnan(cross)) {
                    const Size m = row ? measureBox(it.id, it.main, kInf) : measureBox(it.id, kInf, it.main);
                    cross = row ? m.h : m.w;
                }
                it.cross = clampTo(cross, row ? s.minHeight : s.minWidth, row ? s.maxHeight : s.maxWidth);
                lineCross[li] = std::max(lineCross[li], it.cross + it.cStart + it.cEnd);
            }
            if (!cs.wrap && definite(crossAvail)) lineCross[li] = crossAvail;
        }
        float contentCross = gapCross * static_cast<float>(lines.empty() ? 0 : lines.size() - 1);
        for (float c : lineCross) contentCross += c;
        float contentMain = 0;
        for (float u : lineMainUsed) contentMain = std::max(contentMain, u);
        const float finalMain = definite(mainAvail) ? mainAvail : contentMain;
        const float finalCross = definite(crossAvail) ? crossAvail : contentCross;
        const Size result = row ? Size{finalMain, finalCross} : Size{finalCross, finalMain};
        if (!apply) return result;

        // ---- placement
        const float padL = cs.padding.left, padT = cs.padding.top;
        float crossPos = 0;
        for (std::size_t li = 0; li < lines.size(); ++li) {
            auto& line = lines[li];
            const float freeMain = finalMain - lineMainUsed[li];
            float start = 0, between = gapMain;
            const float n = static_cast<float>(line.size());
            if (freeMain > 0) switch (cs.justify) {
                case Justify::Center: start = freeMain / 2; break;
                case Justify::End: start = freeMain; break;
                case Justify::SpaceBetween: if (line.size() > 1) between += freeMain / (n - 1); break;
                case Justify::SpaceAround: start = freeMain / n / 2; between += freeMain / n; break;
                case Justify::SpaceEvenly: start = freeMain / (n + 1); between += freeMain / (n + 1); break;
                default: break;
            }
            float mainPos = start;
            for (std::size_t i : line) {
                Item& it = items[i];
                float cross = it.cross;
                if (it.stretchable) {
                    const Style& s = at(it.id).style;
                    cross = clampTo(lineCross[li] - it.cStart - it.cEnd, row ? s.minHeight : s.minWidth, row ? s.maxHeight : s.maxWidth);
                }
                float off = it.cStart;
                const float room = lineCross[li] - it.cStart - it.cEnd - cross;
                if (it.align == Align::Center) off += room / 2;
                else if (it.align == Align::End) off += room;
                const float m = mainPos + it.mStart, cp = crossPos + off;
                Rect r = row ? Rect{padL + m, padT + cp, it.main, cross} : Rect{padL + cp, padT + m, cross, it.main};
                at(it.id).rect = r;
                layoutNode(it.id, r.w, r.h);
                mainPos += it.mStart + it.main + it.mEnd + between;
            }
            crossPos += lineCross[li] + gapCross;
        }
        return result;
    }

    // Sets the layout of `id`'s subtree for a border box of w x h. A clean node asked again for the same size keeps its result.
    void layoutNode(NodeId id, float w, float h) {
        Node& n = at(id);
        if (!n.dirty && sameBits(n.laidW, w) && sameBits(n.laidH, h)) return;
        const Style& s = n.style;
        const float cw = std::max(0.0f, w - s.padding.horizontal()), ch = std::max(0.0f, h - s.padding.vertical());
        flex(id, cw, ch, true);
        for (NodeId cid : n.children) {   // out of the flow: placed in the node's box by the insets
            Node& c = at(cid);
            if (!c.alive || c.style.position != Position::Absolute) continue;
            const Style& cs = c.style;
            float l = resolve(cs.left, w), r = resolve(cs.right, w), t = resolve(cs.top, h), b = resolve(cs.bottom, h);
            float cwid = resolve(cs.width, w), chei = resolve(cs.height, h);
            if (std::isnan(cwid) && !std::isnan(l) && !std::isnan(r)) cwid = w - l - r;
            if (std::isnan(chei) && !std::isnan(t) && !std::isnan(b)) chei = h - t - b;
            if (std::isnan(cwid) || std::isnan(chei)) {
                const Size m = measureBox(cid, std::isnan(cwid) ? kInf : cwid, std::isnan(chei) ? kInf : chei);
                if (std::isnan(cwid)) cwid = m.w;
                if (std::isnan(chei)) chei = m.h;
            }
            cwid = clampTo(cwid, cs.minWidth, cs.maxWidth);
            chei = clampTo(chei, cs.minHeight, cs.maxHeight);
            const float x = !std::isnan(l) ? l : (!std::isnan(r) ? w - r - cwid : 0.0f);
            const float y = !std::isnan(t) ? t : (!std::isnan(b) ? h - b - chei : 0.0f);
            c.rect = {x, y, cwid, chei};
            layoutNode(cid, cwid, chei);
        }
        n.laidW = w; n.laidH = h;
        n.dirty = false;
    }
};

Tree::Tree() : impl_(std::make_unique<Impl>()) {}
Tree::~Tree() = default;
Tree::Tree(Tree&&) noexcept = default;
Tree& Tree::operator=(Tree&&) noexcept = default;

NodeId Tree::add(const Style& style, NodeId parent, MeasureFn measure) {
    Impl& d = *impl_;
    NodeId id;
    if (!d.free.empty()) { id = d.free.back(); d.free.pop_back(); d.nodes[id] = {}; }
    else { id = static_cast<NodeId>(d.nodes.size()); d.nodes.emplace_back(); }
    Impl::Node& n = d.at(id);
    n.style = style;
    n.measure = std::move(measure);
    if (parent != kNone) { n.parent = parent; d.at(parent).children.push_back(id); }
    d.invalidate(id);
    return id;
}

void Tree::remove(NodeId node) {
    Impl& d = *impl_;
    Impl::Node& n = d.at(node);
    if (!n.alive) return;
    for (NodeId c : std::vector<NodeId>(n.children)) remove(c);
    if (n.parent != kNone) {
        auto& sib = d.at(n.parent).children;
        std::erase(sib, node);
        d.invalidate(n.parent);
    }
    n = {};
    n.alive = false;
    d.free.push_back(node);
}

void Tree::setStyle(NodeId node, const Style& style) {
    if (impl_->at(node).style == style) return;
    impl_->at(node).style = style;
    impl_->invalidate(node);
}
const Style& Tree::style(NodeId node) const { return impl_->at(node).style; }
void Tree::setMeasure(NodeId node, MeasureFn measure) { impl_->at(node).measure = std::move(measure); impl_->invalidate(node); }
void Tree::markDirty(NodeId node) { impl_->invalidate(node); }
NodeId Tree::parent(NodeId node) const { return impl_->at(node).parent; }
std::span<const NodeId> Tree::children(NodeId node) const { return impl_->at(node).children; }

void Tree::append(NodeId parent, NodeId child) {
    Impl& d = *impl_;
    Impl::Node& c = d.at(child);
    if (c.parent != kNone) { std::erase(d.at(c.parent).children, child); d.invalidate(c.parent); }
    c.parent = parent;
    d.at(parent).children.push_back(child);
    d.invalidate(child);
}

void Tree::compute(NodeId root, float availW, float availH) {
    Impl& d = *impl_;
    Impl::Node& n = d.at(root);
    const Style& s = n.style;
    float w = resolve(s.width, availW), h = resolve(s.height, availH);
    if (std::isnan(w)) w = availW;
    if (std::isnan(h)) h = availH;
    w = clampTo(w, s.minWidth, s.maxWidth);
    h = clampTo(h, s.minHeight, s.maxHeight);
    n.rect = {s.margin.left, s.margin.top, w, h};
    d.layoutNode(root, w, h);
}

Rect Tree::rect(NodeId node) const { return impl_->at(node).rect; }

Rect Tree::absolute(NodeId node) const {
    const Impl& d = *impl_;
    Rect r = d.at(node).rect;
    for (NodeId p = d.at(node).parent; p != kNone; p = d.at(p).parent) { r.x += d.at(p).rect.x; r.y += d.at(p).rect.y; }
    return r;
}

Rect Tree::pixels(NodeId node, float scale) const {
    const Rect a = absolute(node);
    const float x0 = std::round(a.x * scale), y0 = std::round(a.y * scale), x1 = std::round((a.x + a.w) * scale), y1 = std::round((a.y + a.h) * scale);
    return {x0 / scale, y0 / scale, (x1 - x0) / scale, (y1 - y0) / scale};
}

bool Tree::dirty(NodeId node) const { return impl_->at(node).dirty; }

}  // namespace darksister::layout
