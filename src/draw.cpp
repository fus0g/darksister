// SPDX-License-Identifier: MIT
// draw - implementation of module darksister.draw.
module darksister.draw;
import std;
import darksister.util;
import darksister.font;

namespace darksister {

float DrawList::text(FontAtlas& font, float x, float y, std::string_view s, Color c,
           float maxX) {
    const float cw = font.cellW(), base = y + font.baseline();
    for (std::size_t i = 0; i < s.size();) {
        char32_t cp = decodeUtf8(s, i);
        if (cp < 0x20 || cp == 0x7f) cp = (cp == '\t') ? ' ' : 0xFFFD;
        if (x + cw > maxX) break;
        if (cp != ' ') glyph(font.glyph(cp), x, base, c);
        x += cw;
    }
    return x;
}

float DrawList::titleText(FontAtlas& font, float x, float y, std::string_view s, Color c) {
    const float base = std::round(y) + font.titleBaseline();
    const ShapedText& st = font.shapeTitle(s);
    for (const ShapedGlyph& g : st.glyphs) glyph(font.titleShapedGlyph(g.face, g.id), x + g.x, base + g.y, c);
    return x + st.width;
}

float DrawList::uiText(FontAtlas& font, float x, float y, std::string_view s, Color c,
             float maxX) {
    const float base = std::round(y) + font.uiBaseline();
    const ShapedText& st = font.shapeUi(s);
    float end = 0;   // the pen position after the last glyph drawn
    for (const ShapedGlyph& g : st.glyphs) {
        const Glyph& gl = font.uiShapedGlyph(g.face, g.id);
        if (x + g.x + gl.advance > maxX + 0.5f) return x + end;
        glyph(gl, x + g.x, base + g.y, c);
        end = g.x + gl.advance;
    }
    return x + st.width;
}

}  // namespace darksister
