// SPDX-License-Identifier: MIT
// codeview - implementation of module darksister.codeview.
module darksister.codeview;
import std;
import darksister.util;
import darksister.textbuffer;

namespace darksister::ui {

void CodeView::draw(Painter& p, TextDocument& d, const CodeStyle& st) const {
    const Rect& e = area;
    const float s = p.scale, line = lineH;
    const float sy = std::round(d.scrollY), sx = std::round(d.scrollX);
    const float baseX = textX - sx;
    const int total = d.buf.lineCount();
    const int first = std::max(0, static_cast<int>(std::floor(sy / line)));
    const int last = std::min(total - 1, static_cast<int>(std::floor((sy + e.h) / line)));
    const Pos selA = d.selBegin(), selB = d.selEnd();
    const bool hasSel = d.hasSelection();
    auto colXOf = [&](int ln, int col) {
        return colX ? colX(ln, col) : static_cast<float>(displayCol(d.buf.line(ln), col, d.tabWidth)) * cell;
    };
    std::optional<std::pair<Pos, Pos>> bracket;
    if (!hasSel) bracket = d.matchBracket();

    // Background layers: current line, anything the program wants under the selection, the selection.
    for (int ln = first; ln <= last; ++ln) {
        const float y = e.y + static_cast<float>(ln) * line - sy;
        const std::string& str = d.buf.line(ln);
        if (!hasSel && ln == d.cursor.line) p.fill(e.x, y, e.w, line, st.lineHl);
        if (lineBackground) lineBackground(ln, y);
        if (hasSel && ln >= selA.line && ln <= selB.line) {
            const int c0 = ln == selA.line ? selA.col : 0;
            const int c1 = ln == selB.line ? selB.col : static_cast<int>(str.size());
            const float x0 = baseX + colXOf(ln, c0);
            float x1 = baseX + colXOf(ln, c1);
            if (ln < selB.line) x1 += cell * 0.6f;
            p.fill(x0, y, x1 - x0, line, active ? st.selection : st.selectionIdle);
        }
    }
    if (bracket) {
        for (Pos bp : {bracket->first, bracket->second}) {
            if (bp.line < first || bp.line > last) continue;
            const float x = baseX + colXOf(bp.line, bp.col);
            const float y = e.y + static_cast<float>(bp.line) * line - sy, t = std::max(1.0f, std::round(s));
            p.fill(x, y, cell, t, st.bracket); p.fill(x, y + line - t, cell, t, st.bracket);
            p.fill(x, y, t, line, st.bracket); p.fill(x + cell - t, y, t, line, st.bracket);
        }
    }

    // Text.
    std::vector<Tok> toks;
    for (int ln = first; ln <= last; ++ln) {
        const float y = e.y + static_cast<float>(ln) * line - sy;
        const std::string& str = d.buf.line(ln);
        d.hl.highlight(d.buf, ln, toks);
        const float baseline = y + p.font.baseline();
        float x = baseX;
        int dcol = 0;
        const float right = e.right();
        if (!str.empty()) {   // indent guides for leading whitespace
            std::size_t ws = 0;
            int cols = 0;
            while (ws < str.size() && (str[ws] == ' ' || str[ws] == '\t')) { cols += str[ws] == '\t' ? d.tabWidth : 1; ++ws; }
            if (ws < str.size())
                for (int g = 0; g < cols / d.tabWidth; ++g)
                    p.fill(baseX + static_cast<float>(g * d.tabWidth) * cell, y, std::max(1.0f, std::round(s * 0.5f)), line, st.guide);
        }
        const std::vector<CodeInlay>* hints = inlays ? inlays(ln) : nullptr;
        std::size_t hi = 0;
        for (std::size_t i = 0; i < str.size() && x < right;) {
            const std::size_t start = i;
            while (hints && hi < hints->size() && (*hints)[hi].col <= static_cast<int>(start)) { (*hints)[hi].draw(x, y); x += (*hints)[hi].width; ++hi; }
            char32_t cp = decodeUtf8(str, i);
            if (cp == '\t') {
                const int adv = d.tabWidth - dcol % d.tabWidth;
                dcol += adv;
                x += static_cast<float>(adv) * cell;
                continue;
            }
            if (cp != ' ' && x + cell > textX) {
                if (cp < 0x20 || cp == 0x7f) cp = 0xFFFD;
                const Tok tok = toks[start];
                p.dl.glyph(p.font.glyph(cp), x, baseline, textColor ? textColor(ln, tok) : st.syntax[static_cast<std::size_t>(tok)]);
            }
            x += cell;
            ++dcol;
        }
        while (hints && hi < hints->size() && x < right) { (*hints)[hi].draw(x, y); x += (*hints)[hi].width; ++hi; }   // hints at the end of the line
    }
    if (afterText) afterText(first, last, baseX);

    if (caret) {
        const float cwid = caret->xr - caret->xl, chei = caret->yb - caret->yt;
        p.fill(baseX + caret->xl, e.y + caret->yt - sy, cwid, chei, st.caret, std::min(cwid, chei) / 2);
    }
    if (afterCaret) afterCaret(first, last, baseX);

    // Gutter (opaque, so scrolled-away text disappears beneath it).
    p.fill(e.x, e.y, gutterW, e.h, st.bg);
    for (int ln = first; ln <= last; ++ln) {
        const float y = e.y + static_cast<float>(ln) * line - sy;
        const std::string num = std::to_string(ln + 1);
        const bool cur = ln == d.cursor.line;
        if (cur && !hasSel) p.fill(e.x, y, gutterW, line, st.lineHl);
        p.dl.text(p.font, e.x + gutterW - 1.5f * cell - static_cast<float>(num.size()) * cell, y, num, cur ? st.lineNumActive : st.lineNum);
        if (gutterLine) gutterLine(ln, y);
    }
    if (afterGutter) afterGutter(first, last);
}

}  // namespace darksister::ui
