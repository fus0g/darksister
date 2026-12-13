// SPDX-License-Identifier: MIT
// widgets - implementation of module darksister.widgets.
module darksister.widgets;
import std;
import darksister.util;

namespace darksister::ui {

CardGrid CardGrid::fit(const Rect& area, float minW, float aspect, float extra, float gap) {
    CardGrid g;
    g.area = area;
    g.gap = gap;
    g.cols = std::max(1, static_cast<int>((area.w + gap) / std::max(1.0f, minW + gap)));
    g.cardW = std::floor((area.w - gap * static_cast<float>(g.cols - 1)) / static_cast<float>(g.cols));
    g.cardH = std::min(area.h, std::round(g.cardW * aspect + extra));
    g.rows = std::max(1, static_cast<int>((area.h + gap) / std::max(1.0f, g.cardH + gap)));
    return g;
}

Rect CardGrid::cell(int i, int first) const {
    const int row = i / cols - first;
    if (i < 0 || row < 0 || row >= rows) return {};
    return {area.x + static_cast<float>(i % cols) * (cardW + gap), area.y + static_cast<float>(row) * (cardH + gap), cardW, cardH};
}

int CardGrid::maxFirst(int count) const { return std::max(0, (count + cols - 1) / cols - rows); }

int CardGrid::reveal(int i, int first) const {
    const int row = std::max(0, i) / cols;
    return std::max(0, row < first ? row : row >= first + rows ? row - rows + 1 : first);
}

int CardGrid::move(int sel, int count, Key key) const {
    if (count <= 0) return 0;
    int to = sel;
    switch (key) {
        case Key::Left: to = sel - 1; break;
        case Key::Right: to = sel + 1; break;
        case Key::Up: to = sel >= cols ? sel - cols : sel; break;
        case Key::Down: to = sel / cols < (count - 1) / cols ? sel + cols : sel; break;   // the last row may be short
        case Key::PageUp: to = std::max(sel % cols, sel - rows * cols); break;
        case Key::PageDown: to = sel + rows * cols; break;
        case Key::Home: to = 0; break;
        case Key::End: to = count - 1; break;
        default: break;
    }
    return std::clamp(to, 0, count - 1);
}

std::string Painter::fit(std::string_view t, float maxW) {
    if (width(t) <= maxW) return std::string(t);
    if (maxW <= 0) return {};
    return font.uiEllipsize(t, maxW);
}

std::vector<std::string> Painter::wrap(std::string_view t, float maxW) {
    std::vector<std::string> lines;
    std::string cur;
    std::size_t i = 0;
    while (i < t.size()) {
        const std::size_t sp = t.find(' ', i);
        const std::string_view word = t.substr(i, sp == std::string_view::npos ? std::string_view::npos : sp - i);
        i = sp == std::string_view::npos ? t.size() : sp + 1;
        if (word.empty()) continue;
        const std::string next = cur.empty() ? std::string(word) : cur + ' ' + std::string(word);
        if (!cur.empty() && width(next) > maxW) { lines.push_back(std::move(cur)); cur = std::string(word); }
        else cur = next;
    }
    if (!cur.empty() || lines.empty()) lines.push_back(std::move(cur));
    return lines;
}

float Painter::labelRight(float xRight, float rowY, float rowH, std::string_view t, Color c) {
    const float w = width(t);
    label(xRight - w, rowY, rowH, t, c);
    return xRight - w;
}

float Painter::labelCenter(float cx, float rowY, float rowH, std::string_view t, Color c) {
    const float w = width(t);
    label(cx - w / 2, rowY, rowH, t, c);
    return w;
}

void Painter::glassPanel(const Rect& r, float radius) {
    const float s = scale, hair = std::max(1.0f, std::round(s * 0.5f));
    fill(r.x - 4 * s, r.y + 3 * s, r.w + 8 * s, r.h + 10 * s, Color{0, 0, 0, 26}, radius + 8 * s);
    fill(r.x - 1.5f * s, r.y + 1.5f * s, r.w + 3 * s, r.h + 5 * s, Color{0, 0, 0, 40}, radius + 3 * s);
    fill(r, theme.panelEdge, radius);
    dl.glass(true);
    fill(r.x + hair, r.y + hair, r.w - 2 * hair, r.h - 2 * hair, theme.panelFill, radius - hair);
    dl.glass(false);
}

Rect scrollThumb(float x, float w, float trackY, float trackH, float extent, float scroll, float maxScroll, float minH) {
    const float thumbH = std::max(minH, trackH * trackH / extent);
    const float thumbY = trackY + (trackH - thumbH) * std::clamp(scroll / maxScroll, 0.0f, 1.0f);
    return {x, thumbY, w, thumbH};
}

Rect scrollThumbH(float y, float h, float trackX, float trackW, float extent, float scroll, float maxScroll, float minW) {
    const Rect t = scrollThumb(y, h, trackX, trackW, extent, scroll, maxScroll, minW);   // the vertical one with the axes swapped
    return {t.y, t.x, t.h, t.w};
}

// ---------------------------------------------------------------- menu

void Menu::place(Painter& p, float x, float y, float W, float H) {
    const float s = p.scale;
    itemH = std::round(p.lineHeight() + 12 * s);
    sepH = std::round(11 * s);
    float maxLabel = 0, maxHint = 0, h = 12 * s;
    for (const auto& it : items) {
        maxLabel = std::max(maxLabel, p.width(it.label));
        maxHint = std::max(maxHint, p.width(it.hint));
        h += it.separator ? sepH : itemH;
    }
    const float w = maxLabel + (maxHint > 0 ? maxHint + 36 * s : 0) + 44 * s;
    rect = {std::clamp(x, 4 * s, std::max(4 * s, W - w - 4 * s)), std::clamp(y, 4 * s, std::max(4 * s, H - h - 4 * s)), w, h};
}

int Menu::itemAt(float px, float py, float scale) const {
    if (!open || !rect.contains(px, py)) return -1;
    float y = rect.y + 6 * scale;
    for (std::size_t i = 0; i < items.size(); ++i) {
        const float h = items[i].separator ? sepH : itemH;
        if (py >= y && py < y + h) return items[i].separator ? -1 : static_cast<int>(i);
        y += h;
    }
    return -1;
}

Menu::KeyResult Menu::key(const KeyEvent& k) {
    auto step = [&](int dir) {
        const int n = static_cast<int>(items.size());
        int i = hover;
        for (int tries = 0; tries < n; ++tries) {
            i = ((i + dir) % n + n) % n;
            if (!items[static_cast<std::size_t>(i)].separator && items[static_cast<std::size_t>(i)].enabled) { hover = i; return; }
        }
    };
    switch (k.key) {
        case Key::Down: if (hover < 0) hover = -1; step(1); return KeyResult::None;
        case Key::Up: if (hover < 0) hover = 0; step(-1); return KeyResult::None;
        case Key::Enter: return KeyResult::Activate;
        case Key::Escape: return KeyResult::Close;
        default: return KeyResult::None;
    }
}

void Menu::draw(Painter& p) const {
    if (!open) return;
    const Rect& r = rect;
    const float s = p.scale, hair = std::max(1.0f, std::round(s * 0.5f));
    p.glassPanel(r, 11 * s);
    float y = r.y + 6 * s;
    for (std::size_t i = 0; i < items.size(); ++i) {
        const MenuItem& it = items[i];
        if (it.separator) {
            p.fill(r.x + 10 * s, y + std::round(sepH / 2), r.w - 20 * s, hair, p.theme.border);
            y += sepH;
            continue;
        }
        if (static_cast<int>(i) == hover && it.enabled) p.fill(r.x + 5 * s, y, r.w - 10 * s, itemH, p.theme.selection, 6 * s);
        const Color tc = it.enabled ? (it.danger ? p.theme.danger : p.theme.text) : p.theme.disabled;
        p.label(r.x + 16 * s, y, itemH, it.label, tc);
        if (!it.hint.empty()) p.labelRight(r.right() - 16 * s, y, itemH, it.hint, p.theme.hint);
        y += itemH;
    }
}

// ---------------------------------------------------------------- tree view

void TreeView::draw(Painter& p, const Rect& panel, const Rect& list, float scroll, int count, const RowFn& row, const ContentFn& content) const {
    const float s = p.scale, sy = std::round(scroll), indent = std::round(16 * s);
    const int first = std::max(0, static_cast<int>(std::floor(sy / rowH)));
    const int last = std::min(count - 1, static_cast<int>(std::floor((sy + list.h) / rowH)));
    for (int i = first; i <= last; ++i) {
        const TreeRow r = row(i);
        const float y = list.y + static_cast<float>(i) * rowH - sy;
        const Rect rr{panel.x + 6 * s, y + 1, panel.w - 12 * s, rowH - 2};
        if (r.selected && focused) p.fill(rr, p.theme.selection, 6 * s);
        else if (r.selected) p.fill(rr, p.theme.rowIdle, 6 * s);
        else if (r.active) p.fill(rr, p.theme.accent.alpha(40), 6 * s);
        else if (r.hover) p.fill(rr, p.theme.rowHover, 6 * s);
        if (r.drop) {
            p.fill(rr, p.theme.accent.alpha(46), 6 * s);
            const float t = std::max(1.0f, std::round(1.5f * s));
            p.fill(rr.x, rr.y, rr.w, t, p.theme.accent.alpha(170)); p.fill(rr.x, rr.bottom() - t, rr.w, t, p.theme.accent.alpha(170));
            p.fill(rr.x, rr.y, t, rr.h, p.theme.accent.alpha(170)); p.fill(rr.right() - t, rr.y, t, rr.h, p.theme.accent.alpha(170));
        }
        const float x = panel.x + 12 * s + static_cast<float>(r.depth) * indent;
        for (int lvl = 0; lvl < r.depth; ++lvl)
            p.fill(std::round(panel.x + 12 * s + static_cast<float>(lvl) * indent + indent * 0.5f), y, std::max(1.0f, std::round(s * 0.5f)), rowH, p.theme.guide);
        content(i, r, y, x + indent);
        if (r.branch)
            Icons::chevron(p.dl, p.font, x + (indent - static_cast<float>(chevronSize)) / 2, y + (rowH - static_cast<float>(chevronSize)) / 2,
                           chevronSize, r.expanded, r.selected && focused ? Color::rgb(0xffffff) : p.theme.dim);
    }
    const float contentH = static_cast<float>(count) * rowH, listH = list.h;
    if (contentH > listH) {
        const float maxS = std::max(1.0f, contentH - listH * 0.5f);
        p.scrollbar(scrollThumb(panel.right() - 9 * s, 5 * s, list.y, listH, contentH + listH * 0.5f, sy, maxS, 24 * s));
    }
}

int TreeView::rowAt(const Rect& list, float scroll, float px, float py, int count) const {
    if (!list.contains(px, py)) return -1;
    const int r = static_cast<int>(std::floor((py - list.y + scroll) / rowH));
    return r < 0 || r >= count ? -1 : r;
}

TreeKey treeKey(const KeyEvent& k, int cur, int count, const TreeRow* row) {
    using Kind = TreeKey::Kind;
    if (count <= 0) return {};
    auto go = [&](int to) { return TreeKey{Kind::Select, std::clamp(to, 0, count - 1)}; };
    switch (k.key) {
        case Key::Up: return go(cur < 0 ? 0 : cur - 1);
        case Key::Down: return go(cur + 1);
        case Key::Home: return go(0);
        case Key::End: return go(count - 1);
        case Key::PageUp: return go(cur - 10);
        case Key::PageDown: return go(cur + 10);
        case Key::Right:
            if (cur >= 0 && row && row->branch) return row->expanded ? go(cur + 1) : TreeKey{Kind::Expand, cur};
            return {};
        case Key::Left:
            if (cur < 0 || !row) return {};
            if (row->branch && row->expanded) return {Kind::Collapse, cur};
            return {Kind::Select, cur, true};
        case Key::Enter: return cur >= 0 ? TreeKey{Kind::Activate, cur} : TreeKey{};
        default: return {};
    }
}

// ---------------------------------------------------------------- tab bar model

void TabBar::sync(const std::vector<Item>& tabs, const std::function<float(const std::string&)>& naturalWidth, bool snap) {
    std::unordered_set<const void*> live;
    for (const Item& t : tabs) live.insert(t.key);
    std::unordered_map<const void*, Anim> liveMap;
    std::vector<Anim> ghosts;
    const void* lastLive = nullptr;
    for (auto& e : anim_) {
        if (e.ghost) { if (e.w >= 0.6f) ghosts.push_back(std::move(e)); continue; }
        if (live.contains(e.key)) { lastLive = e.key; liveMap.emplace(e.key, std::move(e)); }
        else { e.ghost = true; e.target = 0; e.anchor = lastLive; ghosts.push_back(std::move(e)); }
    }
    std::vector<Anim> next;
    auto emitGhosts = [&](const void* anchor) {
        for (auto& g : ghosts)
            if (!g.used && g.anchor == anchor) { g.used = true; next.push_back(g); }
    };
    emitGhosts(nullptr);
    for (const Item& t : tabs) {
        Anim e;
        if (auto it = liveMap.find(t.key); it != liveMap.end()) e = std::move(it->second);
        else { e.key = t.key; e.w = 0; e.x = -1; }
        e.name = t.name;
        e.target = naturalWidth(e.name);
        e.ghost = false;
        next.push_back(std::move(e));
        emitGhosts(t.key);
    }
    for (auto& g : ghosts) if (!g.used) next.push_back(g);
    anim_ = std::move(next);
    if (snap)
        for (auto& e : anim_) { e.w = e.target; e.x = -1; }
}

void TabBar::layout(const Rect& strip, float s, const void* current, bool snap) {
    placed.clear();
    hits.clear();
    float x = 8 * s;   // offsets are relative to the strip, so tabs move rigidly with their pane
    const float gap = 2 * s;
    int idx = 0;
    // Too many tabs: first shrink them (down to a minimum), then show a window of them that follows the current tab
    // (the mouse wheel over the strip moves it). Tabs outside the window are not drawn.
    std::vector<Anim*> liveTabs;
    for (auto& e : anim_) if (!e.ghost) liveTabs.push_back(&e);
    std::unordered_set<const Anim*> hidden;
    {
        const int n = static_cast<int>(liveTabs.size());
        const float avail = std::max(0.0f, strip.w - 16 * s);
        float sum = 0;
        for (auto* e : liveTabs) sum += e->target;
        const float gaps = gap * static_cast<float>(std::max(0, n - 1));
        if (n > 0 && sum + gaps > avail) {
            const float minW = 110 * s, f = std::max(0.0f, (avail - gaps) / sum);
            for (auto* e : liveTabs) e->target = std::min(e->target, std::max(minW, e->target * f));
            float total = gaps;
            for (auto* e : liveTabs) total += e->target;
            if (total > avail) {   // still too wide: a window of tabs
                int curIdx = 0;
                for (int i = 0; i < n; ++i) if (liveTabs[static_cast<std::size_t>(i)]->key == current) curIdx = i;
                auto fits = [&](int first, int upto) {
                    float w = 0;
                    for (int i = first; i <= upto; ++i) w += liveTabs[static_cast<std::size_t>(i)]->target + (i > first ? gap : 0);
                    return w <= avail;
                };
                if (lastCur_ != current) wheeled_ = false;
                if (!wheeled_) {   // keep the current tab in view (until the user scrolls the strip by hand)
                    first_ = std::min(first_, curIdx);
                    while (first_ < curIdx && !fits(first_, curIdx)) ++first_;
                }
                first_ = std::clamp(first_, 0, n - 1);
                while (first_ > 0 && fits(first_ - 1, n - 1)) --first_;   // do not scroll past the end
                int last = first_;
                while (last + 1 < n && fits(first_, last + 1)) ++last;
                for (int i = 0; i < n; ++i)
                    if (i < first_ || i > last) hidden.insert(liveTabs[static_cast<std::size_t>(i)]);
            } else first_ = 0;
        } else first_ = 0;
        lastCur_ = current;
    }
    if (snap)
        for (auto* e : liveTabs) e->w = e->target;   // no animation: use the fitted widths right away
    for (auto& e : anim_) {
        if (hidden.contains(&e)) {   // out of the window: no room, no drawing, no hit
            e.w = e.target;
            hits.push_back({Rect{-100000, 0, 0, 0}, Rect{-100000, 0, 0, 0}});
            ++idx;
            continue;
        }
        e.tx = x;
        if (e.x < -0.5f) e.x = x;
        const float w = std::max(0.0f, e.w);
        Rect t{strip.x + e.x, strip.y + 5 * s, w, strip.h - 5 * s};
        Rect c{t.right() - 28 * s, t.y, 24 * s, t.h};
        const float alpha = e.target > 0 ? std::clamp(w / e.target, 0.0f, 1.0f) : std::clamp(w / (96 * s), 0.0f, 1.0f);
        Tab out;
        out.rect = t; out.close = c; out.name = e.name; out.alpha = alpha; out.live = !e.ghost;
        out.index = e.ghost ? -1 : idx; out.key = e.key;
        placed.push_back(std::move(out));
        if (!e.ghost) { hits.push_back({t, c}); ++idx; }
        x += w + gap;
    }
}

bool TabBar::step(float dt, bool snap) {
    bool moving = false;
    for (auto& e : anim_) {
        if (snap || std::abs(e.target - e.w) < 0.4f) e.w = e.target;
        else { e.w += (e.target - e.w) * (1.0f - std::exp(-dt * 16.0f)); moving = true; }
        if (snap || std::abs(e.tx - e.x) < 0.4f) e.x = e.tx;
        else { e.x += (e.tx - e.x) * (1.0f - std::exp(-dt * 18.0f)); moving = true; }
    }
    return moving;
}

int TabBar::tabAt(float x, float y) const {
    int found = -1;
    for (std::size_t i = 0; i < hits.size(); ++i)
        if (hits[i].tab.contains(x, y)) found = static_cast<int>(i);
    return found;
}

int TabBar::dropIndex(float x, int skip) const {
    int idx = 0;
    for (std::size_t i = 0; i < hits.size(); ++i) {
        if (static_cast<int>(i) == skip) continue;
        const Rect& t = hits[i].tab;
        if (x > t.x + t.w / 2) ++idx;
    }
    return idx;
}

float TabBar::markerX(const Rect& strip, float s, int insertAt, int skip) const {
    float x = strip.x + 8 * s;
    int seen = 0;
    for (std::size_t i = 0; i < hits.size(); ++i) {
        if (static_cast<int>(i) == skip) continue;
        if (seen == insertAt) break;
        x = hits[i].tab.right() + 1 * s;
        ++seen;
    }
    return x;
}

// ---------------------------------------------------------------- tab strip

void drawTabs(Painter& p, const Rect& strip, const std::vector<Tab>& tabs, bool paneFocused, const TabStyle& st,
              const std::function<void(float, float, const std::string&, float)>& icon,
              const std::function<void(float, float, int, Color)>& closeIcon) {
    const float s = p.scale;
    p.fill(strip, st.stripBg);
    auto fade = [](Color c, float a) { return c.alpha(static_cast<std::uint8_t>(static_cast<float>(c.a) * a)); };
    for (const Tab& e : tabs) {
        const Rect& t = e.rect;
        if (t.w < 2) continue;
        const float al = e.alpha * (e.dragged ? 0.35f : 1.0f);
        if (e.active) {
            p.fill(t, fade(st.activeBg, al), 9 * s);
            p.fill(t.x, t.y + t.h - 12 * s, t.w, 12 * s, fade(st.activeBg, al));   // square off the bottom: merges with the content below
            p.fill(t.x + 12 * s, t.y, std::max(0.0f, t.w - 24 * s), std::round(2 * s), fade(paneFocused ? p.theme.accent : p.theme.accent.alpha(90), al), std::round(s));
        } else if (e.hover) {
            p.fill(t.x + 1 * s, t.y + 3 * s, t.w - 2 * s, t.h - 3 * s, fade(st.hoverBg, al), 8 * s);
        }
        const float ix = t.x + 14 * s;
        icon(ix, t.y + (t.h - st.iconSize) / 2 + s, e.name, (e.active ? 1.0f : 0.7f) * al);
        const Color tc = fade(e.active && paneFocused ? p.theme.text : (e.active ? st.activeText : p.theme.dim), al);
        p.label(ix + st.iconSize + 8 * s, t.y + s, t.h, e.name, tc, e.close.x - 2 * s);
        if (!e.live) continue;
        if (e.modified && !e.overClose) {
            const float dot = std::round(7 * s);
            p.fill(e.close.x + (e.close.w - dot) / 2, t.y + (t.h - dot) / 2 + s, dot, dot, fade(p.theme.accent, al), dot / 2);
        } else if (e.active || e.hover) {
            const float bs = std::round(18 * s);
            if (e.overClose) p.fill(e.close.x + (e.close.w - bs) / 2, t.y + (t.h - bs) / 2 + s, bs, bs, Color::rgb(0xffffff, 28), 5 * s);
            closeIcon(std::round(e.close.x + (e.close.w - static_cast<float>(st.closeSize)) / 2), std::round(t.y + (t.h - static_cast<float>(st.closeSize)) / 2 + s),
                      st.closeSize, e.overClose ? Color::rgb(0xffffff) : p.theme.dim);
        }
    }
}

// ---------------------------------------------------------------- tooltip

Rect tooltip(Painter& p, float x, float y, float right, std::string_view name, std::string_view keys) {
    const float s = p.scale;
    const float w = p.width(name) + p.width(keys) + 44 * s, h = std::round(p.lineHeight() + 14 * s);
    const Rect r{std::min(x, right - w - 8 * s), y, w, h};
    p.glassPanel(r, 8 * s);
    p.label(r.x + 12 * s, r.y, r.h, name, p.theme.text);
    p.labelRight(r.right() - 12 * s, r.y, r.h, keys, p.theme.dim);
    return r;
}

// ---------------------------------------------------------------- text fields

std::size_t caretFromX(FontAtlas& font, std::string_view t, float relX) {
    std::size_t best = 0;
    float bestD = std::abs(relX);
    for (std::size_t i = 0; i < t.size();) {
        i = utf8Next(t, i);
        const float d = std::abs(relX - font.uiWidth(t.substr(0, i)));
        if (d < bestD) { bestD = d; best = i; }
    }
    return best;
}

void fieldSelection(Painter& p, const LineEdit& t, std::size_t start, float x0, float maxX, float y, float h) {
    if (!t.hasSelection()) return;
    auto [a, b] = t.selection();
    a = std::max(a, start);
    b = std::max(b, start);
    const std::string_view v = t.text;
    const float xa = std::min(maxX, x0 + p.width(v.substr(start, a - start))), xb = std::min(maxX, x0 + p.width(v.substr(start, b - start)));
    if (xb > xa) p.fill(xa, y, xb - xa, h, p.theme.accent.alpha(110), 3 * p.scale);
}

// ---------------------------------------------------------------- terminal view

namespace {

Color termColor(std::uint32_t c, Color def) { return c ? Color::rgb(c & 0xFFFFFF) : def; }

}  // namespace

void drawTerminal(Painter& p, const Terminal& term, float x0, float y0, float cwid, float lineH, int scroll,
                  const TerminalSelection* selection, TerminalCursor cursor, const TerminalStyle& st) {
    const float s = p.scale;
    int s0r = 0, s0c = 0, s1r = -1, s1c = 0;
    const bool haveSel = selection != nullptr;
    if (haveSel) {
        s0r = selection->anchorRow; s0c = selection->anchorCol; s1r = selection->row; s1c = selection->col;
        if (s0r > s1r || (s0r == s1r && s0c > s1c)) { std::swap(s0r, s1r); std::swap(s0c, s1c); }
    }
    const Color defFg = st.fg, defBg = st.bg;
    for (int r = 0; r < term.rows(); ++r) {
        const float y = y0 + static_cast<float>(r) * lineH;
        auto row = term.viewRow(r, scroll);
        const int absr = term.scrollbackSize() + r - scroll;
        const int n = std::min(static_cast<int>(row.size()), term.cols());
        for (int c = 0; c < n;) {   // backgrounds, in runs
            const TermCell& cell = row[static_cast<std::size_t>(c)];
            const bool inv = cell.attr & TermCell::Inverse;
            std::uint32_t bgv = inv ? (cell.fg ? cell.fg : st.inverseBg) : cell.bg;
            bool sel = haveSel && ((absr > s0r || (absr == s0r && c >= s0c)) && (absr < s1r || (absr == s1r && c <= s1c)));
            int e = c + 1;
            while (e < n) {
                const TermCell& o = row[static_cast<std::size_t>(e)];
                const bool oi = o.attr & TermCell::Inverse;
                const std::uint32_t ob = oi ? (o.fg ? o.fg : st.inverseBg) : o.bg;
                const bool os = haveSel && ((absr > s0r || (absr == s0r && e >= s0c)) && (absr < s1r || (absr == s1r && e <= s1c)));
                if (ob != bgv || os != sel) break;
                ++e;
            }
            if (sel) p.fill(x0 + static_cast<float>(c) * cwid, y, static_cast<float>(e - c) * cwid, lineH, st.selection);
            else if (bgv) p.fill(x0 + static_cast<float>(c) * cwid, y, static_cast<float>(e - c) * cwid, lineH, termColor(bgv, defBg));
            c = e;
        }
        for (int c = 0; c < n; ++c) {
            const TermCell& cell = row[static_cast<std::size_t>(c)];
            const bool inv = cell.attr & TermCell::Inverse;
            Color fg = inv ? (cell.bg ? termColor(cell.bg, defBg) : defBg) : termColor(cell.fg, defFg);
            if (cell.attr & TermCell::Dim) fg = fg.alpha(150);
            if (cell.attr & TermCell::Bold && !cell.fg && !inv) fg = st.boldFg;
            const float x = x0 + static_cast<float>(c) * cwid;
            if (cell.ch != U' ' && cell.ch != 0) p.dl.glyph(p.font.glyph(cell.ch), x, y + p.font.baseline(), fg);
            if (cell.attr & TermCell::Underline) p.fill(x, y + lineH - std::max(2.0f, std::round(2 * s)), cwid, std::max(1.0f, std::round(s)), fg);
            if (cell.attr & TermCell::Strike) p.fill(x, y + lineH / 2, cwid, std::max(1.0f, std::round(s)), fg);
        }
    }
    if (cursor == TerminalCursor::None) return;
    const float cx = x0 + static_cast<float>(term.cursorCol()) * cwid, cy = y0 + static_cast<float>(term.cursorRow()) * lineH;
    if (cursor == TerminalCursor::Block) {
        p.fill(cx, cy, cwid, lineH, st.cursor.alpha(220));
        const TermCell& cell = term.cell(term.cursorRow(), term.cursorCol());
        if (cell.ch != U' ') p.dl.glyph(p.font.glyph(cell.ch), cx, cy + p.font.baseline(), defBg);
    } else {
        const float t = std::max(1.0f, std::round(s));
        p.fill(cx, cy, cwid, t, st.cursor); p.fill(cx, cy + lineH - t, cwid, t, st.cursor);
        p.fill(cx, cy, t, lineH, st.cursor); p.fill(cx + cwid - t, cy, t, lineH, st.cursor);
    }
}

}  // namespace darksister::ui
