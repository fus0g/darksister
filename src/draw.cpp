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

namespace {

std::uint64_t mixHash(std::uint64_t h, std::uint64_t v) { h ^= v + 0x9e3779b97f4a7c15ull + (h << 6) + (h >> 2); return h; }

}  // namespace

void DrawList::fillPath(FontAtlas& font, float x, float y, const Path& path, Color c, FillRule rule) {
    if (path.empty() || c.a == 0) return;
    const float ix = std::floor(x), iy = std::floor(y);
    const float qx = std::round((x - ix) * 4) / 4, qy = std::round((y - iy) * 4) / 4;   // a quarter pixel is as fine as the eye sees
    const std::uint64_t key = (1ull << 61) | (mixHash(mixHash(mixHash(path.hash(), static_cast<std::uint64_t>(rule) + 1), static_cast<std::uint64_t>(qx * 4)), static_cast<std::uint64_t>(qy * 4) + 7) & 0x1FFFFFFFFFFFFFFFull);
    if (const Glyph* g = font.findImage(key)) { glyph(*g, ix, iy, c); return; }
    const Mask m = rasterizeFill(path, rule, qx, qy);
    const Glyph& g = m.empty() ? font.image(key, 1, 1, [](std::uint8_t* p) { p[0] = 0; })
                               : font.image(key, m.width, m.height, [&](std::uint8_t* out) { std::memcpy(out, m.px.data(), m.px.size()); }, static_cast<float>(m.x), static_cast<float>(m.y));
    glyph(g, ix, iy, c);
}

void DrawList::strokePath(FontAtlas& font, float x, float y, const Path& path, const StrokeStyle& style, Color c) {
    if (path.empty() || c.a == 0 || style.width <= 0) return;
    const float ix = std::floor(x), iy = std::floor(y);
    const float qx = std::round((x - ix) * 4) / 4, qy = std::round((y - iy) * 4) / 4;
    std::uint64_t h = mixHash(path.hash(), std::bit_cast<std::uint32_t>(style.width));
    h = mixHash(h, static_cast<std::uint64_t>(style.cap) * 16 + static_cast<std::uint64_t>(style.join));
    h = mixHash(h, std::bit_cast<std::uint32_t>(style.miterLimit));
    const std::uint64_t key = (1ull << 60) | (mixHash(mixHash(h, static_cast<std::uint64_t>(qx * 4)), static_cast<std::uint64_t>(qy * 4) + 7) & 0x0FFFFFFFFFFFFFFFull);
    if (const Glyph* g = font.findImage(key)) { glyph(*g, ix, iy, c); return; }
    const Mask m = rasterizeStroke(path, style, qx, qy);
    const Glyph& g = m.empty() ? font.image(key, 1, 1, [](std::uint8_t* p) { p[0] = 0; })
                               : font.image(key, m.width, m.height, [&](std::uint8_t* out) { std::memcpy(out, m.px.data(), m.px.size()); }, static_cast<float>(m.x), static_cast<float>(m.y));
    glyph(g, ix, iy, c);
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
