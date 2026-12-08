// SPDX-License-Identifier: MIT
// widgets - implementation of module darksister.widgets.
module darksister.widgets;
import std;
import darksister.util;

namespace darksister::ui {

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
