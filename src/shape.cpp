// SPDX-License-Identifier: MIT
// shape - implementation of module darksister.font: text shaping with HarfBuzz, the Unicode bidirectional algorithm for mixed-direction
// text, and font fallback per run. See FontAtlas::shapeUi in font.cppm for what a caller gets.
module;
#include <stddef.h>   // stb_truetype 1.28 uses size_t without declaring it
#include "stb_truetype.h"
#include <hb.h>
module darksister.font;
import std;
import darksister.bidi;
import darksister.util;

namespace darksister {

namespace {

// A HarfBuzz font made from a face's bytes. Owned by the face (type-erased, so the module interface needs no HarfBuzz header).
struct HbFont {
    hb_blob_t* blob = nullptr;
    hb_face_t* face = nullptr;
    hb_font_t* font = nullptr;
    ~HbFont() {
        if (font) hb_font_destroy(font);
        if (face) hb_face_destroy(face);
        if (blob) hb_blob_destroy(blob);
    }
};

hb_font_t* fontOf(std::shared_ptr<void>& slot, const std::vector<char>& data) {
    if (!slot) {
        auto h = std::make_shared<HbFont>();
        h->blob = hb_blob_create(data.data(), static_cast<unsigned>(data.size()), HB_MEMORY_MODE_READONLY, nullptr, nullptr);
        h->face = hb_face_create(h->blob, 0);
        h->font = hb_font_create(h->face);
        const int upem = static_cast<int>(hb_face_get_upem(h->face));
        hb_font_set_scale(h->font, upem, upem);   // positions come back in font units; the caller scales them to pixels
        slot = std::move(h);
    }
    return static_cast<HbFont*>(slot.get())->font;
}

constexpr std::size_t kMaxCachedStrings = 4096;

}  // namespace

ShapedText FontAtlas::shape(Role& role, std::string_view s) {
    ShapedText out;
    if (role.faces.empty()) return out;
    // 1. the text as code points; control characters are not drawn
    std::u32string cps;
    std::vector<std::uint32_t> clusterOf;   // for each kept code point, its index in the original text (by code point)
    {
        std::uint32_t n = 0;
        for (std::size_t i = 0; i < s.size(); ++n) {
            const char32_t cp = decodeUtf8(s, i);
            if (cp < 0x20 || cp == 0x7f) continue;
            cps.push_back(cp);
            clusterOf.push_back(n);
        }
    }
    if (cps.empty()) return out;

    // 2. directions: levels by the bidirectional algorithm (all 0 for text with no right-to-left letters)
    std::vector<std::uint8_t> levels(cps.size(), 0);
    std::vector<bool> removed(cps.size(), false);
    if (needsBidi(cps)) {
        BidiResult r = resolveBidi(cps, BidiBase::Auto);
        levels = std::move(r.levels);
        removed = std::move(r.removed);
    }

    // 3. level runs in logical order; each is shaped on its own and the runs are then put in display order (rule L2)
    struct Run { std::size_t from, to; int level; };
    std::vector<Run> runs;
    for (std::size_t i = 0; i < cps.size(); ++i) {
        if (removed[i]) continue;
        if (!runs.empty() && runs.back().level == levels[i] && runs.back().to == i) runs.back().to = i + 1;
        else if (!runs.empty() && runs.back().level == levels[i]) runs.back().to = i + 1;   // (removed characters in between do not split a run)
        else runs.push_back({i, i + 1, levels[i]});
    }
    std::vector<std::uint8_t> runLevels;
    for (const Run& r : runs) runLevels.push_back(static_cast<std::uint8_t>(r.level));
    const std::vector<int> displayOrder = visualOrder(runLevels);

    hb_buffer_t* buf = hb_buffer_create();
    hb_unicode_funcs_t* uf = hb_unicode_funcs_get_default();
    float pen = 0;
    for (int ri : displayOrder) {
        const Run& run = runs[static_cast<std::size_t>(ri)];
        const bool rtl = run.level % 2 == 1;
        // 4. split the run where the script or the face changes (Common and Inherited characters stay with their neighbours)
        struct Seg { std::size_t from, to; int face; hb_script_t script; };
        std::vector<Seg> segs;
        hb_script_t script = HB_SCRIPT_COMMON;
        int face = -1;
        for (std::size_t i = run.from; i < run.to; ++i) {
            if (removed[i]) continue;
            const hb_script_t sc = hb_unicode_script(uf, cps[i]);
            const bool neutral = sc == HB_SCRIPT_COMMON || sc == HB_SCRIPT_INHERITED || sc == HB_SCRIPT_UNKNOWN;
            int f = faceFor(role, cps[i], face);
            if (f < 0) f = face >= 0 ? face : 0;   // no font has it: it is drawn with the current face as a missing-glyph box
            const bool newSeg = segs.empty() || (!neutral && script != HB_SCRIPT_COMMON && sc != script) || f != face;
            if (newSeg) {
                segs.push_back({i, i + 1, f, neutral ? script : sc});
                face = f;
                if (!neutral) script = sc;
            } else {
                segs.back().to = i + 1;
                if (!neutral && segs.back().script == HB_SCRIPT_COMMON) segs.back().script = sc;
                if (!neutral) script = sc;
            }
        }
        if (rtl) std::ranges::reverse(segs);   // right to left: the logically first segment is the rightmost
        // 5. shape each segment
        for (const Seg& seg : segs) {
            Face& fc = *role.faces[static_cast<std::size_t>(seg.face)];
            hb_buffer_clear_contents(buf);
            hb_buffer_add_utf32(buf, reinterpret_cast<const std::uint32_t*>(cps.data()) + seg.from, static_cast<int>(seg.to - seg.from), 0, static_cast<int>(seg.to - seg.from));
            hb_buffer_set_direction(buf, rtl ? HB_DIRECTION_RTL : HB_DIRECTION_LTR);
            hb_buffer_set_script(buf, seg.script == HB_SCRIPT_UNKNOWN ? HB_SCRIPT_COMMON : seg.script);
            hb_buffer_set_language(buf, hb_language_get_default());
            hb_shape(fontOf(fc.hb, fc.data), buf, nullptr, 0);
            unsigned count = 0;
            const hb_glyph_info_t* info = hb_buffer_get_glyph_infos(buf, &count);
            const hb_glyph_position_t* pos = hb_buffer_get_glyph_positions(buf, &count);
            for (unsigned g = 0; g < count; ++g) {
                ShapedGlyph sg;
                sg.face = seg.face;
                sg.id = info[g].codepoint;
                sg.x = pen + static_cast<float>(pos[g].x_offset) * fc.scale;
                sg.y = -static_cast<float>(pos[g].y_offset) * fc.scale;
                sg.cluster = clusterOf[seg.from + info[g].cluster];
                out.glyphs.push_back(sg);
                pen += static_cast<float>(pos[g].x_advance) * fc.scale;
            }
        }
    }
    hb_buffer_destroy(buf);
    out.width = pen;
    return out;
}

const ShapedText& FontAtlas::shapedCached(Role& role, std::string_view s) {
    if (auto it = role.shaped.find(s); it != role.shaped.end()) return it->second;
    if (role.shaped.size() >= kMaxCachedStrings) role.shaped.clear();   // simple and bounded; strings on screen are re-shaped once
    return role.shaped.emplace(std::string(s), shape(role, s)).first->second;
}

const ShapedText& FontAtlas::shapeUi(std::string_view s) { return shapedCached(ui_, s); }

const ShapedText& FontAtlas::shapeTitle(std::string_view s) { return shapedCached(title_.faces.empty() ? ui_ : title_, s); }

}  // namespace darksister
