// SPDX-License-Identifier: MIT
module darksister.dialog;
import std;
import darksister.draw;
import darksister.font;
import darksister.icons;
import darksister.geometry;
import darksister.lineedit;
import darksister.widgets;
import darksister.util;

namespace darksister::ui {

void dimBackdrop(Painter& p, const DialogStyle& st, const Rect& area) { p.fill(area, st.backdrop); }

Rect modalPanel(Hits& hits, const Rect& area, float s, float w, float h) {
    const float pw = std::min(w * s, area.w - 60 * s), ph = std::min(h * s, area.h - 80 * s);
    const Rect r{area.x + std::round((area.w - pw) / 2), area.y + std::round((area.h - ph) / 2), std::round(pw), std::round(ph)};
    hits.add(r, kPanelId);
    return r;
}

void splitPanel(Painter& p, const DialogStyle& st, const Rect& r, float sideW) {
    const float s = p.scale, gap = std::round(6 * s), rad = std::round(12 * s);
    p.fill(r.x, r.y, sideW, r.h, st.sideBg, rad);
    p.fill(r.x + sideW + gap, r.y, r.w - sideW - gap, r.h, st.mainBg, rad);
}

void button(Painter& p, Hits& hits, const DialogStyle& st, const Rect& r, std::string_view label, int id, bool primary, char32_t icon) {
    const float s = p.scale;
    hits.add(r, id);
    const bool hot = hits.hot(id);
    if (primary) p.fill(r, hot ? st.accent.mix(Color::rgb(0xffffff), 0.14f) : st.accent, r.h / 2);
    else {
        p.fill(r, Color::rgb(0xffffff, hot ? 60 : 34), r.h / 2);
        p.fill(r.x + 1, r.y + 1, r.w - 2, r.h - 2, hot ? st.pillHot : st.pillIdle, r.h / 2 - 1);
    }
    float x = r.x + 16 * s;
    const Color tc = primary ? Color::rgb(0xffffff) : st.text;
    if (icon) {
        const int ip = std::max(14, static_cast<int>(std::round(p.lineHeight() * 1.15f)));
        Icons::glyph(p.dl, p.font, x, r.y + (r.h - static_cast<float>(ip)) / 2, ip, icon, primary ? Color::rgb(0xffffff) : st.dim);
        x += static_cast<float>(ip) + 10 * s;
        p.label(x, r.y, r.h, label, tc, r.right() - 8 * s);
    } else {
        p.labelCenter(r.x + r.w / 2, r.y, r.h, label, tc);
    }
}

void textField(Painter& p, Hits& hits, const DialogStyle& st, const Rect& r, const LineEdit& t, bool focused, int id, std::string_view placeholder, bool caretOn) {
    const float s = p.scale;
    hits.add(r, id);
    p.fill(r, focused ? st.accent : Color::rgb(0xffffff, hits.hot(id) ? 56 : 34), 8 * s);
    p.fill(r.x + 1, r.y + 1, r.w - 2, r.h - 2, st.fieldBg, 7.5f * s);
    const float x0 = r.x + 10 * s, maxX = r.right() - 10 * s;
    std::size_t start = 0;
    const std::size_t cur = std::min(t.cur, t.text.size());
    while (start < cur && p.width(std::string_view(t.text).substr(start, cur - start)) > maxX - x0 - 4 * s) start = utf8Next(t.text, start);
    const std::string_view shown = std::string_view(t.text).substr(start);
    if (focused) fieldSelection(p, t, start, x0, maxX, r.y + 7 * s, r.h - 14 * s);
    if (t.text.empty()) p.label(x0, r.y, r.h, placeholder, st.placeholder, maxX);
    else p.label(x0, r.y, r.h, shown, st.text, maxX);
    if (focused && caretOn) {
        const float cx = x0 + p.width(std::string_view(t.text).substr(start, cur - start));
        p.fill(std::round(cx), r.y + 8 * s, std::max(2.0f, std::round(1.4f * s)), r.h - 16 * s, st.caret, s);
    }
}

void checkbox(Painter& p, Hits& hits, const DialogStyle& st, const Rect& r, bool on, std::string_view label, int id) {
    const float s = p.scale;
    hits.add(r, id);
    const float bs = std::round(20 * s);
    const Rect box{r.x, r.y + (r.h - bs) / 2, bs, bs};
    p.fill(box, on ? st.accent : Color::rgb(0xffffff, hits.hot(id) ? 70 : 44), 6 * s);
    if (!on) p.fill(box.x + 1, box.y + 1, bs - 2, bs - 2, st.fieldBg, 5.5f * s);
    else {
        const int ip = std::max(12, static_cast<int>(std::round(bs * 0.85f)));
        Icons::glyph(p.dl, p.font, box.x + (bs - static_cast<float>(ip)) / 2, box.y + (bs - static_cast<float>(ip)) / 2, ip, 0xF012C, Color::rgb(0xffffff));
    }
    p.label(box.right() + 12 * s, r.y, r.h, label, st.text);
}

float chip(Painter& p, Hits& hits, const DialogStyle& st, float x, float y, std::string_view label, int id, bool on) {
    const float s = p.scale;
    const float w = p.width(label) + 34 * s;
    const Rect b{x, y, w, std::round(34 * s)};
    hits.add(b, id);
    p.fill(b, on ? st.accent : Color::rgb(0xffffff, hits.hot(id) ? 56 : 34), 8 * s);
    if (!on) p.fill(b.x + 1, b.y + 1, b.w - 2, b.h - 2, st.chipBg, 7.5f * s);
    p.labelCenter(b.x + b.w / 2, b.y, b.h, label, on ? Color::rgb(0xffffff) : st.text);
    return w;
}

void actionRow(Painter& p, Hits& hits, const DialogStyle& st, const Rect& row, std::string_view label, std::string_view keys, int id, char32_t icon, bool primary) {
    const float s = p.scale, hair = std::max(1.0f, std::round(0.8f * s));
    hits.add(row, id);
    const bool hot = hits.hot(id);
    const Color edge = primary ? st.accent.alpha(hot ? 230 : 170) : Color::rgb(0xffffff, hot ? 60 : 34);
    p.fill(row, edge, row.h / 2);   // the same outlined pill as the toolbar and the activity bar
    p.fill(row.x + hair, row.y + hair, row.w - 2 * hair, row.h - 2 * hair, hot ? st.pillHot : st.pillIdle, row.h / 2 - hair);
    const int ip = std::max(15, static_cast<int>(std::round(row.h * 0.42f)));
    Icons::glyph(p.dl, p.font, row.x + 18 * s, row.y + (row.h - static_cast<float>(ip)) / 2, ip, icon, primary ? st.accent.mix(Color::rgb(0xffffff), 0.14f) : Color::rgb(0xffffff));
    const float kx = row.right() - 18 * s;
    p.labelRight(kx, row.y, row.h, keys, st.placeholder);
    p.label(row.x + 18 * s + static_cast<float>(ip) + 12 * s, row.y, row.h, label, st.text, kx - p.width(keys) - 10 * s);
}

void toggle(Painter& p, Hits& hits, const DialogStyle& st, const Rect& sw, bool on, int id, bool live) {
    const float s = p.scale;
    if (live) hits.add(sw, id);
    p.fill(sw, on ? st.accent : Color::rgb(0xffffff, hits.hot(id) ? 70 : 44), sw.h / 2);
    if (!on) p.fill(sw.x + 1, sw.y + 1, sw.w - 2, sw.h - 2, st.fieldBg, sw.h / 2 - 1);
    const float kn = sw.h - std::round(8 * s);
    p.fill(on ? sw.right() - kn - 4 * s : sw.x + 4 * s, sw.y + 4 * s, kn, kn, on ? Color::rgb(0xffffff) : st.dim, kn / 2);
}

void roundButton(Painter& p, Hits& hits, const DialogStyle& st, const Rect& b, char32_t glyph, int id, bool live) {
    if (live) hits.add(b, id);
    const bool hot = hits.hot(id);
    p.fill(b, Color::rgb(0xffffff, hot ? 60 : 34), b.w / 2);
    p.fill(b.x + 1, b.y + 1, b.w - 2, b.h - 2, hot ? st.pillHot : st.pillIdle, b.w / 2 - 1);
    const int ip = std::max(12, static_cast<int>(std::round(b.w * 0.6f)));
    Icons::glyph(p.dl, p.font, b.x + (b.w - static_cast<float>(ip)) / 2, b.y + (b.h - static_cast<float>(ip)) / 2, ip, glyph, st.text);
}

float stepper(Painter& p, Hits& hits, const DialogStyle& st, float xr, float rowY, float rowH, std::string_view value, int idMinus, int idPlus, bool live) {
    const float s = p.scale, bsz = std::round(28 * s), vw = std::round(70 * s);
    const float by = rowY + (rowH - bsz) / 2;
    roundButton(p, hits, st, {xr - bsz, by, bsz, bsz}, 0xF0415, idPlus, live);                    // plus
    p.labelCenter(xr - bsz - vw / 2, rowY, rowH, value, st.text);
    roundButton(p, hits, st, {xr - bsz - vw - bsz, by, bsz, bsz}, 0xF0376, idMinus, live);        // minus
    return xr - 2 * bsz - vw;
}

void flatIconButton(Painter& p, Hits& hits, const DialogStyle& st, const Rect& rb, char32_t glyph, int id) {
    hits.add(rb, id);
    if (hits.hot(id)) p.fill(rb, Color::rgb(0xffffff, 26), rb.w / 2);
    const int ip = std::max(12, static_cast<int>(std::round(rb.w * 0.62f)));
    Icons::glyph(p.dl, p.font, rb.x + (rb.w - static_cast<float>(ip)) / 2, rb.y + (rb.h - static_cast<float>(ip)) / 2, ip, glyph, st.dim);
}

void sectionRow(Painter& p, Hits& hits, const DialogStyle& st, const Rect& row, std::string_view label, int id, bool on) {
    const float s = p.scale;
    hits.add(row, id);
    if (on) p.fill(row, st.accent.alpha(60), 8 * s);
    else if (hits.hot(id)) p.fill(row, Color::rgb(0xffffff, 16), 8 * s);
    p.label(row.x + 14 * s, row.y, row.h, label, on ? st.text : st.dim, row.right() - 8 * s);
}

}  // namespace darksister::ui
