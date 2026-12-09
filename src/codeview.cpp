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

// ---------------------------------------------------------------- caret, clicks, selection

bool CaretAnimator::chase(float& lo, float& hi, float tlo, float thi, float dt, float snapDist) {
    const float travel = (tlo + thi) - (lo + hi);
    if (std::abs(travel) * 0.5f > snapDist) { lo = tlo; hi = thi; return false; }
    constexpr float rate = 32.0f;  // 1/seconds: ~95% of the way in about 90 ms
    const float k = 1.0f - std::exp(-dt * rate);
    lo += (tlo - lo) * k;
    hi += (thi - hi) * k;
    if (std::abs(tlo - lo) < 0.2f && std::abs(thi - hi) < 0.2f) { lo = tlo; hi = thi; return false; }
    return true;
}

bool CaretAnimator::step(const TextDocument& d, float tx, float cellW, float lineH, float s, float textW, float editorH, float dt, bool snap) {
    const float w = std::max(2.0f, std::round(1.6f * s));
    const float ty = static_cast<float>(d.cursor.line) * lineH + 1;
    const float tyb = ty + lineH - 2;
    if (!init || doc != &d || cell != cellW || line != lineH || snap) {
        xl = tx; xr = tx + w; yt = ty; yb = tyb; init = true; doc = &d; cell = cellW; line = lineH;
        return false;
    }
    const bool mx = chase(xl, xr, tx, tx + w, dt, std::max(400.0f, textW * 1.5f));
    const bool my = chase(yt, yb, ty, tyb, dt, std::max(200.0f, editorH * 1.2f));
    return mx || my;
}

int ClickCounter::press(float x, float y, float scale) {
    const auto now = std::chrono::steady_clock::now();
    const bool near = std::abs(x - x_) < 4 * scale && std::abs(y - y_) < 4 * scale;
    count_ = (near && now - time_ < std::chrono::milliseconds(450)) ? count_ % 3 + 1 : 1;
    time_ = now;
    x_ = x;
    y_ = y;
    return count_;
}

Pos posAtPoint(const TextDocument& d, const Rect& area, float textX, float lineH, float cell, float mx, float my, const std::function<int(int, float)>& dcolAt) {
    const float y = my - area.y + std::round(d.scrollY);
    const int line = std::clamp(static_cast<int>(std::floor(y / lineH)), 0, d.buf.lineCount() - 1);
    const float x = mx - textX + std::round(d.scrollX);
    const int dcol = dcolAt ? dcolAt(line, x) : std::max(0, static_cast<int>(std::floor(x / cell + 0.5f)));
    return {line, byteColAt(d.buf.line(line), dcol, d.tabWidth)};
}

bool pressInText(TextDocument& d, Pos at, bool shift, ClickCounter& clicks, float mx, float my, float scale) {
    switch (clicks.press(mx, my, scale)) {
        case 1: d.setCursor(at, shift); return true;
        case 2: { auto [a, e] = d.wordRange(at); d.select(a, e); return false; }
        default: d.selectLine(at.line); return false;
    }
}

void dragSelect(TextDocument& d, const Rect& area, float lineH, Pos at, float my) {
    if (my < area.y) d.targetY -= lineH * 0.5f;   // auto-scroll while dragging above / below the text area
    else if (my > area.bottom()) d.targetY += lineH * 0.5f;
    d.setCursor(at, true);
}

// ---------------------------------------------------------------- keys

bool editorKey(TextDocument& d, const KeyEvent& k, int pageRows, const EditorClipboard& clip) {
    const bool ctrl = k.ctrl, shift = k.shift, alt = k.alt;
    auto copy = [&](bool cut) {
        const std::string t = d.hasSelection() ? d.selectedText() : d.lineAt(d.cursor.line) + "\n";
        if (clip.set) clip.set(t);
        if (!cut) return;
        if (d.hasSelection()) { d.buf.breakGroup(); d.deleteSelection(); }
        else d.deleteLines();
    };
    if (ctrl && !alt && k.key == Key::Char) {
        switch (k.ch) {
            case 'z': if (shift) d.redo(); else d.undo(); return true;
            case 'y': d.redo(); return true;
            case 'a': d.selectAll(); return true;
            case 'c': copy(false); return true;
            case 'x': copy(true); return true;
            case 'v': if (!clip.get) return true; if (const std::string t = clip.get(); !t.empty()) d.insertText(t); return true;
            case 'l': d.selectLine(d.cursor.line); return true;
            case '/': d.toggleComment(); return true;
            case 'd': d.duplicateLines(); return true;
            case 'j': d.joinLines(); return true;
            case 'u': if (shift) { d.toggleCase(); return true; } return false;
            case 'k': if (shift) { d.deleteLines(); return true; } return false;
            case ']': d.indentLines(false); return true;
            case '[': d.indentLines(true); return true;
            default: return false;
        }
    }
    const int n = std::max(1, pageRows - 1);
    switch (k.key) {
        case Key::Left: d.moveLeft(shift, ctrl); return true;
        case Key::Right: d.moveRight(shift, ctrl); return true;
        case Key::Up: if (alt && shift) d.copyLines(-1); else if (alt || (ctrl && shift)) d.moveLines(-1); else d.moveVertical(-1, shift); return true;
        case Key::Down: if (alt && shift) d.copyLines(1); else if (alt || (ctrl && shift)) d.moveLines(1); else d.moveVertical(1, shift); return true;
        case Key::Home: if (ctrl) d.docStart(shift); else d.home(shift); return true;
        case Key::End: if (ctrl) d.docEnd(shift); else d.end(shift); return true;
        case Key::PageUp: if (ctrl) return false; d.moveVertical(-n, shift); return true;
        case Key::PageDown: if (ctrl) return false; d.moveVertical(n, shift); return true;
        case Key::Backspace: if (ctrl) d.deleteWordBack(); else d.backspace(); return true;
        case Key::Delete: if (ctrl) d.deleteWordForward(); else d.deleteForward(); return true;
        case Key::Enter: if (alt && !ctrl) return false; if (ctrl && shift) d.insertLineAbove(); else if (ctrl) d.insertLineBelow(); else d.newline(); return true;
        case Key::Tab: if (ctrl) return false; if (shift) d.indentLines(true); else d.tab(); return true;
        case Key::Escape: if (d.hasSelection()) { d.setCursor(d.cursor); return true; } return false;
        default:
            if (!k.text.empty() && !k.alt && !k.ctrl) { d.insertText(k.text); return true; }
            return false;
    }
}

void revealCursor(TextDocument& d, float viewH, float textW, float lineH, float cell) {
    const float top = static_cast<float>(d.cursor.line) * lineH;
    if (top < d.targetY) d.targetY = top;
    else if (top + lineH > d.targetY + viewH) d.targetY = top + lineH - viewH;
    const float x = static_cast<float>(displayCol(d.buf.line(d.cursor.line), d.cursor.col, d.tabWidth)) * cell;
    if (x < d.scrollX) d.scrollX = x;
    else if (x + cell > d.scrollX + textW) d.scrollX = x + cell - textW;
}

// ---------------------------------------------------------------- minimap

void Minimap::rebuild(TextDocument& d) {
    doc_ = &d;
    version_ = d.buf.version();
    tab_ = d.tabWidth;
    const int n = std::min(d.buf.lineCount(), 20000);
    lines_.assign(static_cast<std::size_t>(n), {});
    std::vector<Tok> toks;
    for (int ln = 0; ln < n; ++ln) {
        const std::string& str = d.buf.line(ln);
        if (str.empty()) continue;
        d.hl.highlight(d.buf, ln, toks);
        auto& runs = lines_[static_cast<std::size_t>(ln)];
        int dcol = 0, runStart = -1;
        std::uint8_t runTok = 0;
        auto close = [&] {
            if (runStart >= 0) runs.push_back({static_cast<std::uint16_t>(runStart), static_cast<std::uint16_t>(dcol), runTok});
            runStart = -1;
        };
        for (std::size_t i = 0; i < str.size() && dcol < 160;) {
            const std::size_t start = i;
            const char32_t cp = decodeUtf8(str, i);
            if (cp == '\t') { close(); dcol += d.tabWidth - dcol % d.tabWidth; continue; }
            if (cp == ' ') { close(); ++dcol; continue; }
            const auto t = static_cast<std::uint8_t>(toks[start]);
            if (runStart < 0) { runStart = dcol; runTok = t; }
            else if (t != runTok) { close(); runStart = dcol; runTok = t; }
            ++dcol;
        }
        close();
    }
}

Minimap::Metrics Minimap::metrics(const TextDocument& d, const Rect& mm, float scale, float maxScroll) const {
    const float rowH = std::max(2.0f, std::round(2.6f * scale));
    const float content = static_cast<float>(d.buf.lineCount()) * rowH;
    const float offset = (content > mm.h && maxScroll > 0) ? (d.scrollY / maxScroll) * (content - mm.h) : 0.0f;
    return {rowH, offset, content};
}

float Minimap::jumpTarget(const TextDocument& d, const Rect& mm, float scale, float maxScroll, float lineH, float viewH, float y) const {
    const Metrics m = metrics(d, mm, scale, maxScroll);
    const float line = (y - mm.y + m.offset) / m.rowH;
    return std::clamp(line * lineH - viewH / 2, 0.0f, maxScroll);
}

void Minimap::draw(Painter& p, TextDocument& d, const Rect& mm, float lineH, float viewH, float maxScroll, bool dragging, const CodeStyle& st) {
    if (mm.w <= 0 || mm.h <= 0) return;
    if (stale(d)) rebuild(d);
    const float s = p.scale;
    p.fill(mm, st.bg);   // opaque: also hides text that runs underneath
    p.fill(mm.x, mm.y, std::max(1.0f, std::round(s * 0.5f)), mm.h, st.guide);
    const Metrics m = metrics(d, mm, s, maxScroll);
    const float cs = std::max(1.0f, std::round(s)), barH = std::max(1.0f, std::round(m.rowH * 0.6f));
    const int n = static_cast<int>(lines_.size());
    const int first = std::max(0, static_cast<int>(std::floor(m.offset / m.rowH)));
    const int last = std::min(n - 1, static_cast<int>(std::floor((m.offset + mm.h) / m.rowH)));
    const float x0 = mm.x + 8 * s, xMax = mm.right() - 8 * s;
    for (int ln = first; ln <= last; ++ln) {
        const float y = mm.y + static_cast<float>(ln) * m.rowH - m.offset + std::round((m.rowH - barH) / 2);
        for (const Run& r : lines_[static_cast<std::size_t>(ln)]) {
            const float x = x0 + static_cast<float>(r.c0) * cs;
            if (x >= xMax) break;
            const Color c = r.tok == 0 ? p.theme.text.alpha(120) : st.syntax[r.tok].alpha(190);
            p.fill(x, y, std::min(static_cast<float>(r.c1 - r.c0) * cs, xMax - x), barH, c);
        }
    }
    const float top = d.scrollY / lineH * m.rowH - m.offset;   // the viewport slider
    const float vh = std::min(mm.h, viewH / lineH * m.rowH);
    const float sy = std::clamp(mm.y + top, mm.y, mm.bottom() - vh);
    p.fill(mm.x + 1, sy, mm.w - 1, vh, Color{255, 255, 255, static_cast<std::uint8_t>(dragging ? 38 : 20)});
}

}  // namespace darksister::ui
