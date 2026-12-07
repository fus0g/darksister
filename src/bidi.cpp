// SPDX-License-Identifier: MIT
// bidi - implementation of module darksister.bidi: the Unicode Bidirectional Algorithm, rule by rule as numbered in UAX #9.
module darksister.bidi;
import std;

namespace darksister {

namespace {

struct BidiRange { char32_t lo, hi; BidiClass cls; };
struct BidiBracket { char32_t cp, pair; bool open; };
#include "bidi_data.inc"

using C = BidiClass;

bool isStrong(C c) { return c == C::L || c == C::R || c == C::AL; }
bool isIsolateInitiator(C c) { return c == C::LRI || c == C::RLI || c == C::FSI; }
bool isRemovedClass(C c) { return c == C::LRE || c == C::RLE || c == C::LRO || c == C::RLO || c == C::PDF || c == C::BN; }
bool isNeutralOrIsolate(C c) { return c == C::B || c == C::S || c == C::WS || c == C::ON || isIsolateInitiator(c) || c == C::PDI; }

const BidiBracket* findBracket(char32_t cp) {
    const auto it = std::ranges::lower_bound(kBidiBrackets, cp, {}, &BidiBracket::cp);
    return it != std::end(kBidiBrackets) && it->cp == cp ? &*it : nullptr;
}

// BD16: the angle brackets U+2329 / U+232A are canonically equivalent to U+3008 / U+3009.
char32_t canonicalBracket(char32_t cp) { return cp == 0x2329 ? 0x3008 : cp == 0x232A ? 0x3009 : cp; }

struct Paragraph {
    std::span<const char32_t> text;
    std::vector<C> orig;              // original classes
    std::vector<C> type;              // classes as the rules rewrite them
    std::vector<std::uint8_t> level;
    std::vector<bool> removed;
    std::vector<int> matchingPdi, matchingInitiator;   // BD9
    int paraLevel = 0;
};

// BD9: pair every isolate initiator with its PDI.
void matchIsolates(Paragraph& p) {
    const int n = static_cast<int>(p.text.size());
    p.matchingPdi.assign(static_cast<std::size_t>(n), -1);
    p.matchingInitiator.assign(static_cast<std::size_t>(n), -1);
    std::vector<int> stack;
    for (int i = 0; i < n; ++i) {
        if (isIsolateInitiator(p.orig[static_cast<std::size_t>(i)])) stack.push_back(i);
        else if (p.orig[static_cast<std::size_t>(i)] == C::PDI && !stack.empty()) {
            p.matchingPdi[static_cast<std::size_t>(stack.back())] = i;
            p.matchingInitiator[static_cast<std::size_t>(i)] = stack.back();
            stack.pop_back();
        }
    }
}

// P2 / P3 over [from, to): the first strong character, skipping isolates. Returns 0, 1, or -1 when there is none.
int firstStrongLevel(const Paragraph& p, int from, int to) {
    for (int i = from; i < to; ++i) {
        const C c = p.orig[static_cast<std::size_t>(i)];
        if (c == C::L) return 0;
        if (c == C::R || c == C::AL) return 1;
        if (isIsolateInitiator(c)) {
            const int m = p.matchingPdi[static_cast<std::size_t>(i)];
            if (m < 0) return -1;   // an unmatched initiator isolates the rest of the paragraph
            i = m;
        }
    }
    return -1;
}

constexpr int kMaxDepth = 125;

// X1 - X8: explicit embedding levels and directional overrides.
void explicitLevels(Paragraph& p) {
    struct Entry { int level; C override_; bool isolate; };
    std::vector<Entry> stack{{p.paraLevel, C::ON, false}};   // ON stands for "neutral": no override
    int overflowIsolate = 0, overflowEmbedding = 0, validIsolate = 0;
    const int n = static_cast<int>(p.text.size());
    auto nextLevel = [](int level, bool rtl) { return rtl ? (level + 1) | 1 : (level + 2) & ~1; };
    for (int i = 0; i < n; ++i) {
        const auto k = static_cast<std::size_t>(i);
        const C c = p.orig[k];
        auto applyOverride = [&] { if (stack.back().override_ != C::ON) p.type[k] = stack.back().override_; };
        switch (c) {
            case C::RLE: case C::LRE: case C::RLO: case C::LRO: {   // X2 - X5
                p.removed[k] = true;
                p.level[k] = static_cast<std::uint8_t>(stack.back().level);
                const int nl = nextLevel(stack.back().level, c == C::RLE || c == C::RLO);
                if (nl <= kMaxDepth && overflowIsolate == 0 && overflowEmbedding == 0)
                    stack.push_back({nl, c == C::RLO ? C::R : c == C::LRO ? C::L : C::ON, false});
                else if (overflowIsolate == 0) ++overflowEmbedding;
                break;
            }
            case C::RLI: case C::LRI: case C::FSI: {   // X5a - X5c
                p.level[k] = static_cast<std::uint8_t>(stack.back().level);
                applyOverride();
                bool rtl = c == C::RLI;
                if (c == C::FSI) {
                    const int m = p.matchingPdi[k];
                    rtl = firstStrongLevel(p, i + 1, m < 0 ? n : m) == 1;
                }
                const int nl = nextLevel(stack.back().level, rtl);
                if (nl <= kMaxDepth && overflowIsolate == 0 && overflowEmbedding == 0) { ++validIsolate; stack.push_back({nl, C::ON, true}); }
                else ++overflowIsolate;
                break;
            }
            case C::PDI: {   // X6a
                if (overflowIsolate > 0) --overflowIsolate;
                else if (validIsolate > 0) {
                    overflowEmbedding = 0;
                    while (!stack.back().isolate) stack.pop_back();
                    stack.pop_back();
                    --validIsolate;
                }
                p.level[k] = static_cast<std::uint8_t>(stack.back().level);
                applyOverride();
                break;
            }
            case C::PDF: {   // X7
                p.removed[k] = true;
                p.level[k] = static_cast<std::uint8_t>(stack.back().level);
                if (overflowIsolate > 0) {}
                else if (overflowEmbedding > 0) --overflowEmbedding;
                else if (!stack.back().isolate && stack.size() >= 2) stack.pop_back();
                break;
            }
            case C::B: p.level[k] = static_cast<std::uint8_t>(p.paraLevel); break;   // X8
            case C::BN: p.removed[k] = true; p.level[k] = static_cast<std::uint8_t>(stack.back().level); break;
            default:   // X6
                p.level[k] = static_cast<std::uint8_t>(stack.back().level);
                applyOverride();
        }
    }
}

// One isolating run sequence (BD13): its characters, in order, and the types at its boundaries.
struct Sequence {
    std::vector<int> idx;
    int level = 0;
    C sos = C::L, eos = C::L;
};

// X10: build the isolating run sequences.
std::vector<Sequence> buildSequences(Paragraph& p) {
    const int n = static_cast<int>(p.text.size());
    // level runs over the characters that are not removed
    std::vector<std::vector<int>> runs;
    int curLevel = -1;
    for (int i = 0; i < n; ++i) {
        if (p.removed[static_cast<std::size_t>(i)]) continue;
        if (p.level[static_cast<std::size_t>(i)] != curLevel || runs.empty()) { runs.emplace_back(); curLevel = p.level[static_cast<std::size_t>(i)]; }
        runs.back().push_back(i);
    }
    std::vector<int> runOf(static_cast<std::size_t>(n), -1);
    for (std::size_t r = 0; r < runs.size(); ++r) for (int i : runs[r]) runOf[static_cast<std::size_t>(i)] = static_cast<int>(r);
    std::vector<Sequence> out;
    for (std::size_t r = 0; r < runs.size(); ++r) {
        // a run starts a sequence unless it begins with a PDI that matches an initiator
        const int first = runs[r].front();
        if (p.orig[static_cast<std::size_t>(first)] == C::PDI && p.matchingInitiator[static_cast<std::size_t>(first)] >= 0) continue;
        Sequence s;
        std::size_t cur = r;
        while (true) {
            s.idx.insert(s.idx.end(), runs[cur].begin(), runs[cur].end());
            const int last = runs[cur].back();
            if (!isIsolateInitiator(p.orig[static_cast<std::size_t>(last)])) break;
            const int m = p.matchingPdi[static_cast<std::size_t>(last)];
            if (m < 0 || runOf[static_cast<std::size_t>(m)] < 0) break;
            cur = static_cast<std::size_t>(runOf[static_cast<std::size_t>(m)]);
        }
        s.level = p.level[static_cast<std::size_t>(s.idx.front())];
        // sos / eos: compare with the level of the neighbouring non-removed character, or the paragraph level
        int before = p.paraLevel;
        for (int i = s.idx.front() - 1; i >= 0; --i) if (!p.removed[static_cast<std::size_t>(i)]) { before = p.level[static_cast<std::size_t>(i)]; break; }
        int after = p.paraLevel;
        const int lastIdx = s.idx.back();
        if (!(isIsolateInitiator(p.orig[static_cast<std::size_t>(lastIdx)]) && p.matchingPdi[static_cast<std::size_t>(lastIdx)] < 0))
            for (int i = lastIdx + 1; i < n; ++i) if (!p.removed[static_cast<std::size_t>(i)]) { after = p.level[static_cast<std::size_t>(i)]; break; }
        s.sos = std::max(s.level, before) % 2 ? C::R : C::L;
        s.eos = std::max(s.level, after) % 2 ? C::R : C::L;
        out.push_back(std::move(s));
    }
    return out;
}

// W1 - W7 and N0 - N2 and I1 - I2 on one sequence.
void resolveSequence(Paragraph& p, const Sequence& s) {
    const std::size_t m = s.idx.size();
    auto T = [&](std::size_t i) -> C& { return p.type[static_cast<std::size_t>(s.idx[i])]; };
    // W1
    for (std::size_t i = 0; i < m; ++i) {
        if (T(i) != C::NSM) continue;
        if (i == 0) { T(i) = s.sos; continue; }
        const C prev = T(i - 1);
        T(i) = (isIsolateInitiator(prev) || prev == C::PDI) ? C::ON : prev;
    }
    // W2, W3
    for (std::size_t i = 0; i < m; ++i) {
        if (T(i) == C::EN) {
            C strong = s.sos;
            for (std::size_t j = i; j-- > 0;) if (isStrong(T(j))) { strong = T(j); break; }
            if (strong == C::AL) T(i) = C::AN;
        }
    }
    for (std::size_t i = 0; i < m; ++i) if (T(i) == C::AL) T(i) = C::R;
    // W4
    for (std::size_t i = 1; i + 1 < m; ++i) {
        if (T(i) == C::ES && T(i - 1) == C::EN && T(i + 1) == C::EN) T(i) = C::EN;
        else if (T(i) == C::CS && T(i - 1) == C::EN && T(i + 1) == C::EN) T(i) = C::EN;
        else if (T(i) == C::CS && T(i - 1) == C::AN && T(i + 1) == C::AN) T(i) = C::AN;
    }
    // W5
    for (std::size_t i = 0; i < m;) {
        if (T(i) != C::ET) { ++i; continue; }
        std::size_t j = i;
        while (j < m && T(j) == C::ET) ++j;
        const bool en = (i > 0 && T(i - 1) == C::EN) || (j < m && T(j) == C::EN);
        if (en) for (std::size_t k = i; k < j; ++k) T(k) = C::EN;
        i = j;
    }
    // W6
    for (std::size_t i = 0; i < m; ++i) if (T(i) == C::ES || T(i) == C::ET || T(i) == C::CS) T(i) = C::ON;
    // W7
    for (std::size_t i = 0; i < m; ++i) {
        if (T(i) != C::EN) continue;
        C strong = s.sos;
        for (std::size_t j = i; j-- > 0;) if (T(j) == C::L || T(j) == C::R) { strong = T(j); break; }
        if (strong == C::L) T(i) = C::L;
    }
    // N0: paired brackets
    const C embedDir = s.level % 2 ? C::R : C::L;
    struct Pair { std::size_t open, close; };
    std::vector<Pair> pairs;
    {
        struct Open { char32_t closer; std::size_t pos; };
        std::vector<Open> stack;
        for (std::size_t i = 0; i < m; ++i) {
            if (T(i) != C::ON) continue;
            const char32_t cp = p.text[static_cast<std::size_t>(s.idx[i])];
            const BidiBracket* b = findBracket(cp);
            if (!b) continue;
            if (b->open) {
                if (stack.size() == 63) break;
                stack.push_back({canonicalBracket(b->pair), i});
            } else {
                const char32_t me = canonicalBracket(cp);
                for (std::size_t k = stack.size(); k-- > 0;)
                    if (stack[k].closer == me) { pairs.push_back({stack[k].pos, i}); stack.resize(k); break; }
            }
        }
        std::ranges::sort(pairs, {}, &Pair::open);
    }
    auto strongOf = [](C c) { return (c == C::EN || c == C::AN) ? C::R : c; };
    for (const Pair& pr : pairs) {
        bool foundE = false, foundOpp = false;
        for (std::size_t i = pr.open + 1; i < pr.close; ++i) {
            const C c = strongOf(T(i));
            if (c == embedDir) { foundE = true; break; }
            if (c == C::L || c == C::R) foundOpp = true;
        }
        C set = C::ON;
        if (foundE) set = embedDir;
        else if (foundOpp) {
            C ctx = s.sos;
            for (std::size_t j = pr.open; j-- > 0;) { const C c = strongOf(T(j)); if (c == C::L || c == C::R) { ctx = c; break; } }
            set = ctx != embedDir ? ctx : embedDir;
        }
        if (set == C::ON) continue;
        T(pr.open) = T(pr.close) = set;
        for (const std::size_t b : {pr.open, pr.close})   // NSM that followed a changed bracket follow it
            for (std::size_t j = b + 1; j < m && p.orig[static_cast<std::size_t>(s.idx[j])] == C::NSM; ++j) T(j) = set;
    }
    // N1, N2
    for (std::size_t i = 0; i < m;) {
        if (!isNeutralOrIsolate(T(i))) { ++i; continue; }
        std::size_t j = i;
        while (j < m && isNeutralOrIsolate(T(j))) ++j;
        const C before = i == 0 ? s.sos : strongOf(T(i - 1)), after = j == m ? s.eos : strongOf(T(j));
        const C set = before == after && (before == C::L || before == C::R) ? before : embedDir;
        for (std::size_t k = i; k < j; ++k) T(k) = set;
        i = j;
    }
    // I1, I2
    for (std::size_t i = 0; i < m; ++i) {
        const auto k = static_cast<std::size_t>(s.idx[i]);
        int lv = s.level;
        if (lv % 2 == 0) { if (p.type[k] == C::R) lv += 1; else if (p.type[k] == C::AN || p.type[k] == C::EN) lv += 2; }
        else if (p.type[k] == C::L || p.type[k] == C::EN || p.type[k] == C::AN) lv += 1;
        p.level[k] = static_cast<std::uint8_t>(lv);
    }
}

// L1: separators and trailing white space go back to the paragraph level.
void resetWhitespace(Paragraph& p) {
    const int n = static_cast<int>(p.text.size());
    bool trailing = true;   // inside the white space that ends the line (looking from the end)
    for (int i = n - 1; i >= 0; --i) {
        const auto k = static_cast<std::size_t>(i);
        const C c = p.orig[k];
        if (c == C::B || c == C::S) { p.level[k] = static_cast<std::uint8_t>(p.paraLevel); trailing = true; }
        else if (c == C::WS || isIsolateInitiator(c) || c == C::PDI || isRemovedClass(c)) { if (trailing) p.level[k] = static_cast<std::uint8_t>(p.paraLevel); }
        else trailing = false;
    }
}

}  // namespace

BidiClass bidiClass(char32_t cp) {
    const auto it = std::ranges::upper_bound(kBidiRanges, cp, {}, &BidiRange::lo);
    if (it == std::begin(kBidiRanges)) return BidiClass::L;
    const BidiRange& r = *(it - 1);
    return cp <= r.hi ? r.cls : BidiClass::L;
}

bool needsBidi(std::span<const char32_t> text) {
    for (const char32_t cp : text) {
        if (cp < 0x590) continue;   // Latin, Greek, Cyrillic, ...: nothing right to left below the Hebrew block
        const BidiClass c = bidiClass(cp);
        if (c == BidiClass::R || c == BidiClass::AL || c == BidiClass::AN || (c >= BidiClass::LRE && c <= BidiClass::PDI)) return true;
    }
    return false;
}

BidiResult resolveBidi(std::span<const char32_t> text, BidiBase base) {
    BidiResult res;
    res.levels.assign(text.size(), 0);
    res.removed.assign(text.size(), false);
    bool firstParagraph = true;
    for (std::size_t start = 0; start < text.size() || (start == 0 && text.empty());) {
        std::size_t end = start;
        while (end < text.size() && bidiClass(text[end]) != C::B) ++end;
        if (end < text.size()) ++end;   // the separator belongs to its paragraph
        Paragraph p;
        p.text = text.subspan(start, end - start);
        const std::size_t n = p.text.size();
        p.orig.resize(n);
        for (std::size_t i = 0; i < n; ++i) p.orig[i] = bidiClass(p.text[i]);
        p.type = p.orig;
        p.level.assign(n, 0);
        p.removed.assign(n, false);
        matchIsolates(p);
        p.paraLevel = base == BidiBase::LeftToRight ? 0 : base == BidiBase::RightToLeft ? 1 : std::max(0, firstStrongLevel(p, 0, static_cast<int>(n)));
        explicitLevels(p);
        for (const Sequence& s : buildSequences(p)) resolveSequence(p, s);
        resetWhitespace(p);
        // removed characters take the level of the character before them (or the paragraph level)
        std::uint8_t carry = static_cast<std::uint8_t>(p.paraLevel);
        for (std::size_t i = 0; i < n; ++i) {
            if (p.removed[i]) p.level[i] = carry; else carry = p.level[i];
        }
        for (std::size_t i = 0; i < n; ++i) { res.levels[start + i] = p.level[i]; res.removed[start + i] = p.removed[i]; }
        if (firstParagraph) { res.paragraphLevel = p.paraLevel; firstParagraph = false; }
        if (end == start) break;
        start = end;
    }
    return res;
}

std::vector<int> visualOrder(std::span<const std::uint8_t> levels) {
    std::vector<int> order(levels.size());
    std::iota(order.begin(), order.end(), 0);
    if (levels.empty()) return order;
    int highest = 0, lowestOdd = 255;
    for (const std::uint8_t l : levels) { highest = std::max<int>(highest, l); if (l % 2) lowestOdd = std::min<int>(lowestOdd, l); }
    for (int level = highest; level >= lowestOdd && level >= 1; --level) {
        for (std::size_t i = 0; i < levels.size();) {
            // reverse every maximal run of characters whose level is at least `level` (levels follow the character, not the slot)
            if (levels[static_cast<std::size_t>(order[i])] < level) { ++i; continue; }
            std::size_t j = i;
            while (j < levels.size() && levels[static_cast<std::size_t>(order[j])] >= level) ++j;
            std::reverse(order.begin() + static_cast<std::ptrdiff_t>(i), order.begin() + static_cast<std::ptrdiff_t>(j));
            i = j;
        }
    }
    return order;
}

}  // namespace darksister
