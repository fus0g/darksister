// SPDX-License-Identifier: MIT
// damage - implementation of module darksister.damage.
module darksister.damage;
import std;

namespace darksister {

namespace {

std::uint64_t hashOf(const Instance& q) {
    std::uint64_t h = 1469598103934665603ull;   // FNV-1a over the instance's bytes
    const auto* p = reinterpret_cast<const unsigned char*>(&q);
    for (std::size_t i = 0; i < sizeof q; ++i) { h ^= p[i]; h *= 1099511628211ull; }
    return h;
}

bool sameInstance(const Instance& a, const Instance& b) { return std::memcmp(&a, &b, sizeof a) == 0; }

// The pixels a quad can touch: its rectangle (a ring and the antialiased edge stay inside it), one pixel more for the edge.
IRect footprint(const Instance& q, int width, int height) {
    IRect r{static_cast<int>(std::floor(q.x)) - 1, static_cast<int>(std::floor(q.y)) - 1, static_cast<int>(std::ceil(q.x + q.w)) + 1, static_cast<int>(std::ceil(q.y + q.h)) + 1};
    return r.intersect({0, 0, width, height});
}

}  // namespace

IRect Damage::bounds(int width, int height) const {
    if (full) return {0, 0, width, height};
    IRect b;
    for (const IRect& r : rects) b = b.unite(r);
    return b;
}

Damage DamageTracker::update(const DrawList& dl, Color clear, int width, int height, std::uint64_t version, int maxRects) {
    Damage d;
    const auto items = dl.items();
    const auto segs = dl.segs();
    auto remember = [&] {
        prev_.assign(items.begin(), items.end());
        prevSegs_.assign(segs.begin(), segs.end());
        prevClear_ = clear; prevW_ = width; prevH_ = height; prevVersion_ = version; valid_ = true;
    };
    const bool sameSegs = segs.size() == prevSegs_.size() && std::equal(segs.begin(), segs.end(), prevSegs_.begin(), [](const auto& a, const auto& b) { return a.at == b.at && a.mode == b.mode; });
    if (!valid_ || version != prevVersion_ || width != prevW_ || height != prevH_ || clear.packed() != prevClear_.packed() || !sameSegs) {
        d.full = true;
        remember();
        return d;
    }
    // Glass quads blur what is behind them: a change under one would have to redo the blur well beyond the change. Treat any change as total.
    const bool hasGlass = std::ranges::any_of(segs, [](const auto& s) { return s.mode == DrawList::Mode::Glass; });

    // Common start and end of the two lists are identical: nothing there changed.
    std::size_t head = 0;
    const std::size_t n = std::min(prev_.size(), items.size());
    while (head < n && sameInstance(prev_[head], items[head])) ++head;
    if (head == prev_.size() && head == items.size()) { remember(); return d; }   // identical
    std::size_t tail = 0;
    while (tail < n - head && sameInstance(prev_[prev_.size() - 1 - tail], items[items.size() - 1 - tail])) ++tail;

    // The middle: match identical quads that keep their order (a quad that moved up or down the list does not match, so a changed
    // overlap order is seen); the rest, old and new, is what changed.
    const std::size_t oldFrom = head, oldTo = prev_.size() - tail, newFrom = head, newTo = items.size() - tail;
    std::unordered_map<std::uint64_t, std::vector<std::size_t>> oldByHash;
    for (std::size_t i = oldFrom; i < oldTo; ++i) oldByHash[hashOf(prev_[i])].push_back(i);
    std::unordered_map<std::uint64_t, std::size_t> cursor;
    std::vector<char> oldMatched(prev_.size(), 0);
    std::vector<IRect> raw;
    std::size_t lastOld = oldFrom;
    bool any = false;
    for (std::size_t j = newFrom; j < newTo; ++j) {
        const std::uint64_t h = hashOf(items[j]);
        bool matched = false;
        if (auto it = oldByHash.find(h); it != oldByHash.end()) {
            std::size_t& c = cursor[h];
            auto& idx = it->second;
            while (c < idx.size() && idx[c] < lastOld) ++c;
            if (c < idx.size() && sameInstance(prev_[idx[c]], items[j])) { oldMatched[idx[c]] = 1; lastOld = idx[c] + 1; ++c; matched = true; }
        }
        if (!matched) { raw.push_back(footprint(items[j], width, height)); any = true; }
    }
    for (std::size_t i = oldFrom; i < oldTo; ++i)
        if (!oldMatched[i]) { raw.push_back(footprint(prev_[i], width, height)); any = true; }
    remember();
    if (!any) return d;
    if (hasGlass) { d.full = true; return d; }

    // Merge: overlapping rectangles into one, then join the closest while there are more than `maxRects`.
    std::erase_if(raw, [](const IRect& r) { return r.empty(); });
    bool merged = true;
    while (merged) {
        merged = false;
        for (std::size_t a = 0; a < raw.size() && !merged; ++a)
            for (std::size_t b = a + 1; b < raw.size() && !merged; ++b)
                if (raw[a].intersects(raw[b]) || raw[a].unite(raw[b]).area() <= raw[a].area() + raw[b].area()) {   // touching, or joining costs no more than both
                    raw[a] = raw[a].unite(raw[b]);
                    raw.erase(raw.begin() + static_cast<std::ptrdiff_t>(b));
                    merged = true;
                }
    }
    while (static_cast<int>(raw.size()) > std::max(1, maxRects)) {
        std::size_t ba = 0, bb = 1;
        long long best = std::numeric_limits<long long>::max();
        for (std::size_t a = 0; a < raw.size(); ++a)
            for (std::size_t b = a + 1; b < raw.size(); ++b) {
                const long long grow = raw[a].unite(raw[b]).area() - raw[a].area() - raw[b].area();
                if (grow < best) { best = grow; ba = a; bb = b; }
            }
        raw[ba] = raw[ba].unite(raw[bb]);
        raw.erase(raw.begin() + static_cast<std::ptrdiff_t>(bb));
    }
    d.rects = std::move(raw);
    // if the rectangles cover most of the window, say so: partial redraw and sending is then not worth its bookkeeping
    long long covered = 0;
    for (const IRect& r : d.rects) covered += r.area();
    if (covered * 10 >= static_cast<long long>(width) * height * 7) { d.full = true; d.rects.clear(); }
    return d;
}

}  // namespace darksister
