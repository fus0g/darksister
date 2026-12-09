// SPDX-License-Identifier: MIT
module darksister.controls;
import std;
import darksister.draw;
import darksister.font;
import darksister.icons;
import darksister.geometry;
import darksister.input;
import darksister.lineedit;
import darksister.widgets;
import darksister.util;

namespace darksister::ui {

void pill(Painter& p, const Rect& r, const PillStyle& st) {
    const float hair = std::max(1.0f, std::round(0.8f * p.scale));
    p.fill(r, st.edge, std::min(r.w, r.h) / 2);
    p.fill(r.x + hair, r.y + hair, r.w - 2 * hair, r.h - 2 * hair, st.fill, std::min(r.w, r.h) / 2 - hair);
}

void centeredGlyph(Painter& p, const Rect& r, int size, char32_t glyph, Color c) {
    Icons::glyph(p.dl, p.font, std::round(r.x + (r.w - static_cast<float>(size)) / 2), std::round(r.y + (r.h - static_cast<float>(size)) / 2), size, glyph, c);
}

void dot(Painter& p, float x, float y, float d, Color c) { p.fill(x, y, d, d, c, d / 2); }

void StatusRow::icon(char32_t glyph, int size, float before, Color c) {
    Icons::glyph(p.dl, p.font, x - static_cast<float>(size) - before, row.y + (row.h - static_cast<float>(size)) / 2, size, glyph, c);
    x -= static_cast<float>(size) + before + gap;
}

std::vector<Rect> pillTabs(Painter& p, float x, float bandY, float bandH, const std::vector<std::string>& labels, int active, float pad, float mx, float my,
                           Color textOn, Color textOff) {
    const float s = p.scale;
    std::vector<Rect> out;
    for (std::size_t i = 0; i < labels.size(); ++i) {
        const float w = p.width(labels[i]) + pad * s;
        const Rect r{x, bandY + 5 * s, w, bandH - 10 * s};
        const bool on = active == static_cast<int>(i), hot = r.contains(mx, my);
        if (on) p.fill(r, Color::rgb(0xffffff, 26), 8 * s);
        else if (hot) p.fill(r, Color::rgb(0xffffff, 12), 8 * s);
        p.labelCenter(r.x + r.w / 2, r.y, r.h, labels[i], on ? textOn : textOff);
        out.push_back(r);
        x += w + 4 * s;
    }
    return out;
}

void tintChip(Painter& p, float& x, float y, float h, std::string_view text, Color c) {
    const float s = p.scale, w = p.width(text) + 14 * s;
    p.fill(x, y + 2 * s, w, h - 4 * s, c.alpha(60), (h - 4 * s) / 2);
    p.labelCenter(x + w / 2, y, h, text, c.mix(Color::rgb(0xffffff), 0.35f));
    x += w + 6 * s;
}

void countBadge(Painter& p, float xRight, float rowY, float rowH, std::string_view text, Color textColor) {
    const float s = p.scale, bw = std::max(p.width(text) + 12 * s, 20 * s), bh = std::round(p.lineHeight() + 2 * s);
    const Rect badge{xRight - bw, rowY + (rowH - bh) / 2, bw, bh};
    p.fill(badge, Color::rgb(0xffffff, 26), bh / 2);
    p.labelCenter(badge.x + badge.w / 2, badge.y, badge.h, text, textColor);
}

void iconAction(Painter& p, const Rect& b, char32_t glyph, bool hot, Color iconColor) {
    if (hot) p.fill(b, Color::rgb(0xffffff, 36), 5 * p.scale);
    const int ip = std::max(10, static_cast<int>(std::round(b.h * 0.62f)));
    Icons::glyph(p.dl, p.font, std::round(b.x + (b.w - static_cast<float>(ip)) / 2), std::round(b.y + (b.h - static_cast<float>(ip)) / 2), ip, glyph, iconColor);
}

void toolButton(Painter& p, const Rect& r, char32_t icon, std::string_view label, bool compact, bool hot, Color text, Color textHot) {
    const float s = p.scale;
    const int ip = std::max(12, static_cast<int>(std::round(p.lineHeight() * 0.95f)));
    p.fill(r, Color::rgb(0xffffff, hot ? 34 : 18), 8 * s);
    Icons::glyph(p.dl, p.font, r.x + (compact ? (r.w - static_cast<float>(ip)) / 2 : 10 * s), r.y + (r.h - static_cast<float>(ip)) / 2, ip, icon, hot ? textHot : text);
    if (!compact) p.label(r.x + 10 * s + static_cast<float>(ip) + 6 * s, r.y, r.h, label, hot ? textHot : text);
}

// ---------------------------------------------------------------- list box

void ListBox::scrollToSel(float viewH) {
    const float top = static_cast<float>(sel) * rowH;
    if (top < scroll) scroll = top;
    else if (top + rowH > scroll + viewH) scroll = top + rowH - viewH;
}

int ListBox::rowAt(float areaTop, float y, int count) const {
    const float rel = y - areaTop - topPad + scroll;
    if (rel < 0) return -1;
    const int i = static_cast<int>(rel / rowH);
    return i < count ? i : -1;
}

bool ListBox::key(const KeyEvent& k, int count, float viewH) {
    if (count <= 0) return false;
    const int page = std::max(1, static_cast<int>(viewH / rowH) - 1);
    switch (k.key) {
        case Key::Up: sel = std::max(0, sel - 1); break;
        case Key::Down: sel = std::min(count - 1, sel + 1); break;
        case Key::Home: sel = 0; break;
        case Key::End: sel = count - 1; break;
        case Key::PageUp: sel = std::max(0, sel - page); break;
        case Key::PageDown: sel = std::min(count - 1, sel + page); break;
        default: return false;
    }
    scrollToSel(viewH);
    return true;
}

// ---------------------------------------------------------------- popup list

PopupMetrics popupMetrics(Painter& p, const PopupContent& c) {
    const float s = p.scale, cell = c.cell, rowH = std::round(c.lineH + 4 * s);
    const int rows = static_cast<int>(c.rows.size());
    std::size_t maxLabel = 0, maxDetail = 0;
    for (const PopupItem& it : c.rows) {
        maxLabel = std::max(maxLabel, utf8Length(it.label));
        maxDetail = std::max(maxDetail, utf8Length(it.detail));
    }
    maxDetail = std::min(maxDetail, c.maxDetail);
    const float iconW = std::round(26 * s);
    float w = iconW + static_cast<float>(std::min<std::size_t>(maxLabel, 60) + maxDetail + 4) * cell + 22 * s;
    const float footH = c.footLabel.empty() ? 0.0f : rowH + 6 * s;
    const float footW = (static_cast<float>(utf8Length(c.footDetail) + utf8Length(c.footLabel) + (c.footDetail.empty() ? 0 : 2)) + 2) * cell + 24 * s;
    w = std::min(std::max(w, footW), c.maxWidth);
    const float listH = static_cast<float>(rows) * rowH + 8 * s;
    return {w, listH + footH, rowH, listH, footH, iconW};
}

void drawPopup(Painter& p, const Rect& r, const PopupContent& c, const PopupMetrics& m, const PopupStyle& st) {
    const float s = p.scale, cell = c.cell, line = c.lineH;
    const int rows = static_cast<int>(c.rows.size());
    std::size_t maxDetail = 0;
    for (const PopupItem& it : c.rows) maxDetail = std::max(maxDetail, utf8Length(it.detail));
    maxDetail = std::min(maxDetail, c.maxDetail);
    p.glassPanel(r, 10 * s);
    for (int i = 0; i < rows; ++i) {
        const PopupItem& it = c.rows[static_cast<std::size_t>(i)];
        const float ry = r.y + 4 * s + static_cast<float>(i) * m.rowH;
        if (i == c.sel) p.fill(r.x + 4 * s, ry, r.w - 8 * s, m.rowH, st.accent.alpha(110), 6 * s);
        if (it.glyph) {
            const int ip = std::max(12, static_cast<int>(std::round(16 * s)));
            const Glyph& g = p.font.icon(it.glyph, ip);
            p.dl.glyph(g, r.x + 10 * s, ry + (m.rowH - static_cast<float>(ip)) / 2 + p.font.iconBaseline(ip), it.glyphColor);
        }
        const float ty = ry + (m.rowH - line) / 2;
        p.dl.text(p.font, r.x + 10 * s + m.iconW - 2 * s, ty, it.label, st.text, r.right() - 10 * s - static_cast<float>(maxDetail) * cell);
        if (!it.detail.empty()) {
            std::string det = it.detail;
            if (utf8Length(det) > maxDetail) det.resize(maxDetail);
            p.dl.text(p.font, r.right() - 10 * s - static_cast<float>(utf8Length(det)) * cell, ty, det, st.detail);
        }
    }
    const int n = c.total;
    if (n > rows) {
        const float tx = r.right() - 5 * s, th = (m.listH - 8 * s) * static_cast<float>(rows) / static_cast<float>(n);
        const float ty = r.y + 4 * s + (m.listH - 8 * s - th) * static_cast<float>(c.first) / static_cast<float>(n - rows);
        p.fill(tx, ty, 2.5f * s, th, st.scrollbar, 1.2f * s);
    }
    if (m.footH > 0) {
        const float fy = r.y + m.listH;
        p.fill(r.x + 8 * s, fy - 1, r.w - 16 * s, std::max(1.0f, std::round(0.8f * s)), st.border);
        const float fty = fy + (m.footH - line) / 2 + 1;
        float fx = r.x + 12 * s;
        const float fmax = r.right() - 10 * s;
        if (!c.footDetail.empty()) { p.dl.text(p.font, fx, fty, c.footDetail, st.dim, fmax); fx += static_cast<float>(utf8Length(c.footDetail) + 2) * cell; }
        p.dl.text(p.font, fx, fty, c.footLabel, st.text, fmax);
    }
}

float popupY(float lineTop, float lineH, float h, float bottom, float s) {
    float y = lineTop + lineH + 2 * s;
    if (y + h > bottom) y = lineTop - h - 2 * s;   // flip above
    return y;
}

// ---------------------------------------------------------------- prompt bar

std::vector<std::pair<Rect, int>> drawPromptBar(Painter& p, const Rect& bar, float rowH, const std::vector<PromptField>& fields, int active, bool caretOn,
                                                const PromptStyle& st, const std::function<float(int)>& rightPad,
                                                const std::function<void(int, const Rect&)>& trailing) {
    const float s = p.scale, hair = std::max(1.0f, std::round(s * 0.5f));
    p.fill(bar, st.bg);
    p.fill(bar.x, bar.y, bar.w, hair, st.border);
    std::vector<std::pair<Rect, int>> inputs;
    for (std::size_t i = 0; i < fields.size(); ++i) {
        const PromptField& f = fields[i];
        const float rowY = bar.y + static_cast<float>(i) * rowH;
        const bool on = static_cast<int>(i) == active;
        float x = bar.x + 16 * s;
        const std::string lab = f.label + ":";
        p.label(x, rowY, rowH, lab, on ? st.accent : st.dim);
        x += p.width(lab) + 10 * s;
        const float maxX = bar.right() - (rightPad ? rightPad(static_cast<int>(i)) : 12 * s);
        std::size_t startByte = 0;   // scroll the field so the caret stays visible
        while (startByte < f.cur && p.width(std::string_view(f.text).substr(startByte, f.cur - startByte)) > maxX - x - 8 * s) startByte = utf8Next(f.text, startByte);
        const std::string_view shown = std::string_view(f.text).substr(startByte);
        inputs.emplace_back(Rect{x - 4 * s, rowY, maxX - x + 4 * s, rowH}, static_cast<int>(i));
        if (on) fieldSelection(p, f, startByte, x, maxX, rowY + 5 * s, rowH - 10 * s);
        p.label(x, rowY, rowH, shown, st.text, maxX);
        if (on && caretOn) {
            const float cx = x + p.width(std::string_view(f.text).substr(startByte, f.cur - startByte));
            p.fill(std::round(cx), rowY + 7 * s, std::max(2.0f, std::round(1.4f * s)), rowH - 14 * s, st.caret, s);
        }
        if (trailing) trailing(static_cast<int>(i), Rect{bar.x, rowY, bar.w, rowH});
    }
    return inputs;
}

}  // namespace darksister::ui
