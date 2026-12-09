// SPDX-License-Identifier: MIT
module darksister.panels;
import std;
import darksister.draw;
import darksister.font;
import darksister.geometry;
import darksister.widgets;
import darksister.util;

namespace darksister::ui {

std::string selectedRows(const RowSel& t, const std::function<std::string(int)>& rowText, int rows) {
    int r0 = t.ar, c0 = t.ac, r1 = t.cr, c1 = t.cc;
    if (!t.ordered()) { std::swap(r0, r1); std::swap(c0, c1); }
    std::string out;
    for (int r = r0; r <= r1 && r < rows; ++r) {
        const std::string line = rowText(r);
        const std::size_t a = r == r0 ? std::min<std::size_t>(static_cast<std::size_t>(c0), line.size()) : 0;
        const std::size_t b = r == r1 ? std::min<std::size_t>(static_cast<std::size_t>(c1), line.size()) : line.size();
        if (r > r0) out += '\n';
        if (b > a) out += line.substr(a, b - a);
    }
    return out;
}

std::pair<int, int> LogView::posAt(const Rect& body, float s, float lineH, float cell, int count, const std::function<std::string(int)>& rowText, float x, float y) const {
    if (count == 0) return {0, 0};
    int row = static_cast<int>(std::floor((y - body.y + scroll) / lineH));
    row = std::clamp(row, 0, count - 1);
    const int col = std::max(0, static_cast<int>(std::lround((x - (body.x + 14 * s)) / cell)));
    return {row, byteColAt(rowText(row), col, 4)};
}

void LogView::draw(Painter& p, const Rect& body, float lineH, float cell, int count, const std::function<LogLine(int)>& lineAt, int hoverRow, const RowSel* sel,
                   std::string_view hint, const LogStyle& st, const std::function<void(int, float, const std::string&)>& rowPre,
                   const std::function<void(int, float)>& rowPost) const {
    const float s = p.scale, sy = std::round(scroll);
    const int first = std::max(0, static_cast<int>(std::floor(sy / lineH)));
    const int last = std::min(count - 1, static_cast<int>(std::floor((sy + body.h) / lineH)));
    for (int i = first; i <= last; ++i) {
        const float y = body.y + static_cast<float>(i) * lineH - sy;
        const LogLine ln = lineAt(i);
        if (rowPre) rowPre(i, y, ln.text);
        if (ln.hoverable && i == hoverRow) p.fill(body.x + 4 * s, y, body.w - 8 * s, lineH, st.hover, 4 * s);
        if (rowPost) rowPost(i, y);
        if (sel) {   // selection highlight
            int r0 = sel->ar, c0 = sel->ac, r1 = sel->cr, c1 = sel->cc;
            if (!sel->ordered()) { std::swap(r0, r1); std::swap(c0, c1); }
            if (i >= r0 && i <= r1) {
                const int a = i == r0 ? displayCol(ln.text, std::min<int>(c0, static_cast<int>(ln.text.size())), 4) : 0;
                const int e = i == r1 ? displayCol(ln.text, std::min<int>(c1, static_cast<int>(ln.text.size())), 4) : displayCol(ln.text, static_cast<int>(ln.text.size()), 4) + 1;
                if (e > a) p.fill(body.x + 14 * s + static_cast<float>(a) * cell, y, static_cast<float>(e - a) * cell, lineH, st.selection);
            }
        }
        p.dl.text(p.font, body.x + 14 * s, y, ln.text, ln.color, body.right() - 10 * s);
    }
    if (count == 0 && !hint.empty()) p.dl.text(p.font, body.x + 14 * s, body.y + 0.5f * lineH, hint, st.hint);
    const float ms = maxScroll(count, lineH, body.h);
    if (ms > 0) p.scrollbar(scrollThumb(body.right() - 9 * s, 5 * s, body.y, body.h, ms + body.h, sy, ms, 20 * s));
}

HeaderLayout drawPanelHeader(Painter& p, const Rect& band, Color bg, const std::vector<HeaderTab>& tabs, int active, const std::vector<HeaderButton>& buttons,
                             Color buttonText, Color buttonTextHot, Color hoverBg, Color closeColor, const std::function<void(float, float, int, Color)>& closeIcon,
                             float mx, float my) {
    const float s = p.scale, hh = band.h;
    p.fill(band, bg);
    HeaderLayout out;
    float x = band.x + 8 * s;
    for (std::size_t i = 0; i < tabs.size(); ++i) {
        const HeaderTab& t = tabs[i];
        const float w = p.width(t.text) + 28 * s;
        const Rect r{x, band.y + 4 * s, w, hh - 8 * s};
        out.tabs.push_back(r);
        const bool on = static_cast<int>(i) == active, hot = r.contains(mx, my);
        p.label(x + 14 * s, band.y, hh, t.text, on ? t.active : (hot ? t.hot : t.idle));
        if (on) p.fill(x + 14 * s, band.y + hh - std::round(2 * s) - s, p.width(t.text), std::round(2 * s), t.underline, std::round(s));
        x += w + 2 * s;
    }
    const float xs = std::round(hh * 0.72f);
    out.close = {band.right() - 8 * s - xs, band.y + (hh - xs) / 2, xs, xs};
    float bx = out.close.x;
    for (const HeaderButton& b : buttons) {
        bx -= b.gapBefore * s;
        const float w = p.width(b.label) + 24 * s;
        bx -= w;
        const Rect r{bx, band.y + 4 * s, w, hh - 8 * s};
        out.buttons.push_back(r);
        const bool hot = r.contains(mx, my);
        if (b.hoverFill && hot) p.fill(r, hoverBg, 6 * s);
        p.label(r.x + 12 * s, band.y, hh, b.label, b.hoverFill && hot ? buttonTextHot : buttonText);
    }
    const int ci = std::max(8, static_cast<int>(std::round(p.lineHeight() * 0.7f)));
    if (closeIcon) closeIcon(std::round(out.close.x + (xs - static_cast<float>(ci)) / 2), std::round(out.close.y + (xs - static_cast<float>(ci)) / 2), ci, closeColor);
    return out;
}

}  // namespace darksister::ui
