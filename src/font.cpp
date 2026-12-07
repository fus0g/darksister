// SPDX-License-Identifier: MIT
// font - implementation of module darksister.font.
module;
#include <stddef.h>   // stb_truetype 1.28 uses size_t without declaring it
#include "stb_truetype.h"
module darksister.font;
import std;
import darksister.util;
namespace fs = std::filesystem;

namespace darksister {

std::expected<void, std::string> FontAtlas::setCodeFont(const fs::path& code) {
    std::error_code ec;
    std::vector<fs::path> chosen;
    if (!code.empty() && fs::is_regular_file(code, ec)) chosen.push_back(code);
    else if (auto p = pick(system_, {"jetbrainsmono-regular", "jetbrainsmono[", "cascadiacode", "firacode-regular",
                                     "firamono-regular", "sourcecodepro-regular", "sourcecodepro[",
                                     "adwaitamono-regular", "dejavusansmono.ttf", "liberationmono-regular",
                                     "notosansmono[", "notosansmono-regular", "hack-regular", "ubuntumono-r"}))
        chosen.push_back(*p);
    else if (auto q = pickAnyMono(system_))
        chosen.push_back(*q);
    if (chosen.empty()) return std::unexpected("no monospace font found: install one, or give the path of a font file");
    if (!symbols_.empty()) chosen.push_back(symbols_);   // the icons, behind whatever the code font is
    addFallbacks(system_, chosen);
    if (auto r = loadFaces(code_, chosen, true); !r) return r;
    fontPath_ = chosen.front().string();
    return {};
}

std::expected<void, std::string> FontAtlas::load(const FontSources& sources) {
    std::vector<fs::path>& all = system_;
    all.clear();
    for (const char* dir : {"/usr/share/fonts", "/usr/local/share/fonts"}) scan(dir, all);
    if (const char* home = std::getenv("HOME")) {
        scan(fs::path(home) / ".local/share/fonts", all);
        scan(fs::path(home) / ".fonts", all);
    }
    std::error_code sec;
    symbols_ = !sources.symbols.empty() && fs::is_regular_file(sources.symbols, sec) ? sources.symbols : fs::path();
    if (auto r = setCodeFont(sources.code); !r) return r;
    const std::vector<fs::path> chosen = {fs::path(fontPath_)};

    // ---- UI font: a modern humanist sans (Inter / Adwaita Sans first)
    std::vector<fs::path> ui;
    if (!sources.ui.empty() && fs::is_regular_file(sources.ui, sec)) ui.push_back(sources.ui);
    else if (auto p = pick(all, {"adwaitasans-regular", "inter-regular", "inter[", "inter.", "cantarell-vf", "notosans[",
                                 "notosans-regular", "opensans-regular", "liberationsans-regular", "dejavusans.ttf"}))
        ui.push_back(*p);
    if (ui.empty()) ui = {chosen.front()};  // worst case: reuse the code font
    addFallbacks(all, ui);
    if (auto r = loadFaces(ui_, ui, false); !r) {
        ui = {chosen.front()};
        if (auto r2 = loadFaces(ui_, ui, false); !r2) return r2;
    }
    uiFontPath_ = ui.front().string();
    (void)loadFaces(title_, ui, false);   // same faces, rendered larger, for headings

    // ---- Material Design Icons font (Apache-2.0): all file / folder / toolbar / completion icons
    // Looked for next to the program first (an installed or unpacked copy is relocatable), the source tree last.
    std::vector<fs::path> remix, bases;
    bases = sources.iconDirs;
    std::error_code xec;
    if (const fs::path exe = fs::read_symlink("/proc/self/exe", xec); !xec) bases.push_back(exe.parent_path().parent_path() / "share/darksister");
    bases.emplace_back(DARKSISTER_ASSET_DIR);
    for (const fs::path& base : bases) {
        std::error_code ec;
        if (fs::is_regular_file(base / "materialdesignicons.ttf", ec)) { remix.push_back(base / "materialdesignicons.ttf"); break; }
    }
    if (!remix.empty()) (void)loadFaces(icons_, remix, false);
    setSizes(16, 13);
    return {};
}

void FontAtlas::setSizes(float codePx, float uiPx) {
    configure(code_, codePx, true);
    configure(ui_, uiPx, false);
    if (!title_.faces.empty()) configure(title_, uiPx * 1.85f, false);
    for (Role* r : {&code_, &ui_, &icons_, &title_}) { r->shaped.clear(); r->byId.clear(); }
    titleCache_.clear();
    cache_.clear();
    uiCache_.clear();
    images_.clear();
    atlas_.assign(static_cast<std::size_t>(Size) * Size, 0);
    for (int y = 0; y < 4; ++y)
        for (int x = 0; x < 4; ++x) atlas_[static_cast<std::size_t>(y) * Size + x] = 255;
    shelfX_ = 5; shelfY_ = 0; shelfH_ = 4;
    dirtyLo_ = 0; dirtyHi_ = Size;
    ++generation_;
}

float FontAtlas::iconBaseline(int px) const {
    if (icons_.faces.empty()) return 0;
    const Face& f = *icons_.faces.front();
    int asc = 0, desc = 0, gap = 0;
    stbtt_GetFontVMetrics(&f.info, &asc, &desc, &gap);
    return std::round(static_cast<float>(asc) * stbtt_ScaleForMappingEmToPixels(&f.info, static_cast<float>(px)));
}

const Glyph& FontAtlas::icon(char32_t cp, int px) {
    const std::uint64_t key = (1ull << 62) | (static_cast<std::uint64_t>(cp) << 8) | static_cast<std::uint64_t>(px);
    if (auto it = images_.find(key); it != images_.end()) return it->second;
    Glyph g;
    if (!icons_.faces.empty()) {
        Face& f = *icons_.faces.front();
        const float sc = stbtt_ScaleForMappingEmToPixels(&f.info, static_cast<float>(px));
        const int idx = stbtt_FindGlyphIndex(&f.info, static_cast<int>(cp));
        int x0, y0, x1, y1;
        stbtt_GetGlyphBitmapBox(&f.info, idx, sc, sc, &x0, &y0, &x1, &y1);
        const int w = x1 - x0, h = y1 - y0;
        int px0 = 0, py0 = 0;
        if (idx && w > 0 && h > 0 && place(w, h, px0, py0)) {
            std::vector<unsigned char> bmp(static_cast<std::size_t>(w) * h);
            stbtt_MakeGlyphBitmap(&f.info, bmp.data(), w, h, w, sc, sc, idx);
            for (int row = 0; row < h; ++row)
                std::memcpy(&atlas_[static_cast<std::size_t>(py0 + row) * Size + px0], &bmp[static_cast<std::size_t>(row) * w], static_cast<std::size_t>(w));
            fillGlyph(g, px0, py0, w, h);
            g.x = static_cast<float>(x0);
            g.y = static_cast<float>(y0);
        }
    }
    return images_.emplace(key, g).first->second;
}

float FontAtlas::titleWidth(std::string_view s) { return shapeTitle(s).width; }

float FontAtlas::uiWidth(std::string_view s) { return shapeUi(s).width; }

std::string FontAtlas::uiEllipsize(std::string_view s, float maxW) {
    if (uiWidth(s) <= maxW) return std::string(s);
    const float dots = uiWidth("\xE2\x80\xA6");
    // the longest prefix, cut at a character boundary, that fits with the ellipsis (binary search: the width only grows with the prefix)
    std::vector<std::size_t> cuts;
    for (std::size_t i = 0; i < s.size();) { decodeUtf8(s, i); cuts.push_back(i); }
    std::size_t lo = 0, hi = cuts.size();   // the answer is the number of characters kept, in [lo, hi)
    while (lo < hi) {
        const std::size_t mid = (lo + hi + 1) / 2;
        if (uiWidth(s.substr(0, cuts[mid - 1])) + dots <= maxW) lo = mid; else hi = mid - 1;
    }
    return std::string(s.substr(0, lo == 0 ? 0 : cuts[lo - 1])) + "\xE2\x80\xA6";
}

const Glyph& FontAtlas::image(std::uint64_t key, int w, int h, const std::function<void(std::uint8_t*)>& render, float offsetX, float offsetY) {
    if (auto it = images_.find(key); it != images_.end()) return it->second;
    Glyph g;
    int px = 0, py = 0;
    if (place(w, h, px, py)) {
        std::vector<std::uint8_t> tmp(static_cast<std::size_t>(w) * h);
        render(tmp.data());
        for (int row = 0; row < h; ++row)
            std::memcpy(&atlas_[static_cast<std::size_t>(py + row) * Size + px], &tmp[static_cast<std::size_t>(row) * w],
                        static_cast<std::size_t>(w));
        fillGlyph(g, px, py, w, h);
        g.x = offsetX;
        g.y = offsetY;
    }
    return images_.emplace(key, g).first->second;
}

void FontAtlas::scan(const fs::path& root, std::vector<fs::path>& out) {
    std::error_code ec;
    if (!fs::is_directory(root, ec)) return;
    for (fs::recursive_directory_iterator it(root, fs::directory_options::skip_permission_denied, ec), end;
         it != end; it.increment(ec)) {
        if (ec) break;
        auto ext = lower(it->path().extension().string());
        if (ext == ".ttf" || ext == ".otf" || ext == ".ttc") out.push_back(it->path());
    }
}

std::optional<fs::path> FontAtlas::pickAnyMono(const std::vector<fs::path>& all) {
    for (const auto& p : all) {
        auto n = lower(p.filename().string());
        if (n.find("mono") != std::string::npos && n.find("bold") == std::string::npos &&
            n.find("italic") == std::string::npos && n.find("oblique") == std::string::npos)
            return p;
    }
    return std::nullopt;
}

void FontAtlas::addFallbacks(const std::vector<fs::path>& all, std::vector<fs::path>& chosen) {
    const std::array<std::vector<std::string_view>, 2> fallbacks = {{
        {"dejavusansmono.ttf", "notosansmono[", "dejavusans.ttf"},
        {"symbola", "notosanssymbols"},
    }};
    for (const auto& names : fallbacks)
        if (auto p = pick(all, std::span<const std::string_view>(names)); p && std::ranges::find(chosen, *p) == chosen.end())
            chosen.push_back(*p);
}

std::expected<void, std::string> FontAtlas::loadFaces(Role& role, const std::vector<fs::path>& paths, bool strict) {
    role.faces.clear();
    for (const auto& path : paths) {
        auto data = readFile(path);
        if (!data) {
            if (role.faces.empty()) return std::unexpected("cannot read font " + path.string());
            continue;
        }
        auto face = std::make_unique<Face>();
        face->data.assign(data->begin(), data->end());
        auto* bytes = reinterpret_cast<const unsigned char*>(face->data.data());
        int off = stbtt_GetFontOffsetForIndex(bytes, 0);
        if (off < 0 || !stbtt_InitFont(&face->info, bytes, off)) {
            if (role.faces.empty()) return std::unexpected("unsupported font file " + path.string());
            continue;
        }
        role.faces.push_back(std::move(face));
    }
    (void)strict;
    return {};
}

void FontAtlas::configure(Role& r, float px, bool mono) {
    r.px = px;
    for (auto& f : r.faces) {
        f->scale = stbtt_ScaleForMappingEmToPixels(&f->info, px);
        stbtt_GetFontVMetrics(&f->info, &f->ascent, &f->descent, &f->lineGap);
    }
    auto& p = *r.faces.front();
    const float natural = static_cast<float>(p.ascent - p.descent) * p.scale;
    if (mono) {
        int adv = 0, lsb = 0;
        stbtt_GetCodepointHMetrics(&p.info, 'M', &adv, &lsb);
        cellW_ = std::max(1.0f, std::round(static_cast<float>(adv) * p.scale));
        r.lineH = std::round(px * 1.5f);  // airy, like current editors
        r.baseline = std::round((r.lineH - natural) / 2 + static_cast<float>(p.ascent) * p.scale);
    } else {
        r.lineH = std::ceil(natural);
        r.baseline = std::round(static_cast<float>(p.ascent) * p.scale);
    }
}

bool FontAtlas::place(int w, int h, int& x, int& y) {
    if (shelfX_ + w + 1 > Size) { shelfX_ = 0; shelfY_ += shelfH_ + 1; shelfH_ = 0; }
    if (shelfY_ + h + 1 > Size) return false;
    shelfH_ = std::max(shelfH_, h);
    x = shelfX_;
    y = shelfY_;
    shelfX_ += w + 1;
    dirtyLo_ = std::min(dirtyLo_, y);
    dirtyHi_ = std::max(dirtyHi_, y + h);
    return true;
}

void FontAtlas::fillGlyph(Glyph& g, int px, int py, int w, int h) const {
    g.empty = false;
    g.u0 = static_cast<float>(px) / Size;
    g.v0 = static_cast<float>(py) / Size;
    g.u1 = static_cast<float>(px + w) / Size;
    g.v1 = static_cast<float>(py + h) / Size;
    g.w = static_cast<float>(w);
    g.h = static_cast<float>(h);
}

Glyph FontAtlas::rasterize(Role& role, char32_t cp) {
    const int faceId = faceFor(role, cp, -1);
    if (faceId < 0) return rasterizeId(role, 0, 0);   // nobody has it: the first face's "missing" glyph
    return rasterizeId(role, faceId, stbtt_FindGlyphIndex(&role.faces[static_cast<std::size_t>(faceId)]->info, static_cast<int>(cp)));
}

Glyph FontAtlas::rasterizeId(Role& role, int faceId, int idx) {
    if (faceId < 0 || faceId >= static_cast<int>(role.faces.size())) { faceId = 0; idx = 0; }
    Face* face = role.faces[static_cast<std::size_t>(faceId)].get();
    Glyph g;
    g.index = idx;
    g.face = faceId;
    int adv = 0, lsb = 0;
    stbtt_GetGlyphHMetrics(&face->info, idx, &adv, &lsb);
    g.advance = static_cast<float>(adv) * face->scale;

    int x0, y0, x1, y1;
    stbtt_GetGlyphBitmapBox(&face->info, idx, face->scale, face->scale, &x0, &y0, &x1, &y1);
    const int w = x1 - x0, h = y1 - y0;
    if (w <= 0 || h <= 0) return g;  // blank glyph (space): advance only

    int px = 0, py = 0;
    if (!place(w, h, px, py)) return g;  // atlas full: draw nothing

    std::vector<unsigned char> bmp(static_cast<std::size_t>(w) * h);
    stbtt_MakeGlyphBitmap(&face->info, bmp.data(), w, h, w, face->scale, face->scale, idx);
    static const auto lut = [] {  // slight coverage boost: light-on-dark text looks thin otherwise
        std::array<std::uint8_t, 256> t{};
        for (int i = 0; i < 256; ++i) t[i] = static_cast<std::uint8_t>(std::lround(255.0 * std::pow(i / 255.0, 0.80)));
        return t;
    }();
    for (int row = 0; row < h; ++row)
        for (int col = 0; col < w; ++col)
            atlas_[static_cast<std::size_t>(py + row) * Size + px + col] =
                lut[bmp[static_cast<std::size_t>(row) * w + col]];

    fillGlyph(g, px, py, w, h);
    g.x = static_cast<float>(x0);
    g.y = static_cast<float>(y0);
    return g;
}

const Glyph& FontAtlas::glyphById(Role& role, int face, std::uint32_t id) {
    const std::uint64_t key = (static_cast<std::uint64_t>(static_cast<std::uint32_t>(face)) << 32) | id;
    if (auto it = role.byId.find(key); it != role.byId.end()) return it->second;
    return role.byId.emplace(key, rasterizeId(role, face, static_cast<int>(id))).first->second;
}

namespace {

// File name hints for the fonts that hold a script, by the first character that needs one.
std::vector<std::string_view> scriptHints(char32_t cp) {
    struct Block { char32_t lo, hi; std::initializer_list<std::string_view> names; };
    static const Block blocks[] = {
        {0x0530, 0x058F, {"armenian"}}, {0x0590, 0x05FF, {"hebrew"}}, {0x0600, 0x077F, {"arabic", "naskh", "kufi"}},
        {0x08A0, 0x08FF, {"arabic", "naskh"}}, {0xFB50, 0xFDFF, {"arabic", "naskh"}}, {0xFE70, 0xFEFF, {"arabic", "naskh"}},
        {0x0900, 0x097F, {"devanagari"}}, {0x0980, 0x09FF, {"bengali"}}, {0x0A00, 0x0A7F, {"gurmukhi"}}, {0x0A80, 0x0AFF, {"gujarati"}},
        {0x0B00, 0x0B7F, {"oriya"}}, {0x0B80, 0x0BFF, {"tamil"}}, {0x0C00, 0x0C7F, {"telugu"}}, {0x0C80, 0x0CFF, {"kannada"}},
        {0x0D00, 0x0D7F, {"malayalam"}}, {0x0D80, 0x0DFF, {"sinhala"}}, {0x0E00, 0x0E7F, {"thai"}}, {0x0E80, 0x0EFF, {"lao"}},
        {0x0F00, 0x0FFF, {"tibetan"}}, {0x1000, 0x109F, {"myanmar"}}, {0x10A0, 0x10FF, {"georgian"}}, {0x1200, 0x139F, {"ethiopic"}},
        {0x1780, 0x17FF, {"khmer"}}, {0x2E80, 0xA4CF, {"cjk", "droidsansfallback", "unifont"}}, {0xAC00, 0xD7FF, {"cjk", "hangul", "droidsansfallback"}},
        {0xF900, 0xFAFF, {"cjk"}}, {0xFF00, 0xFFEF, {"cjk", "droidsansfallback"}}, {0x20000, 0x2FFFF, {"cjk"}},
    };
    std::vector<std::string_view> out;
    for (const Block& b : blocks) if (cp >= b.lo && cp <= b.hi) out.insert(out.end(), b.names.begin(), b.names.end());
    return out;
}

}  // namespace

int FontAtlas::faceFor(Role& role, char32_t cp, int preferred) {
    auto has = [&](int i) { return stbtt_FindGlyphIndex(&role.faces[static_cast<std::size_t>(i)]->info, static_cast<int>(cp)) != 0; };
    if (preferred >= 0 && preferred < static_cast<int>(role.faces.size()) && has(preferred)) return preferred;
    for (int i = 0; i < static_cast<int>(role.faces.size()); ++i) if (has(i)) return i;
    return fallbackFace(role, cp);
}

int FontAtlas::fallbackFace(Role& role, char32_t cp) {
    if (cp < 0x80 || role.faces.empty()) return -1;
    const std::uint32_t block = static_cast<std::uint32_t>(cp) >> 7;
    auto covers = [&](int i) { return stbtt_FindGlyphIndex(&role.faces[static_cast<std::size_t>(i)]->info, static_cast<int>(cp)) != 0; };
    if (auto it = role.blockFace.find(block); it != role.blockFace.end()) {
        if (it->second >= 0 && covers(it->second)) return it->second;
        if (it->second < 0) return -1;   // nothing on this machine covers this block
    }
    // Candidates by how likely they are to hold the character: a file named for the script, then the broad "Noto Sans" and
    // "DejaVu" families, then the symbol fonts. Each file is read at most once, and only a handful per call.
    const auto hints = scriptHints(cp);
    struct Cand { int score; const fs::path* path; };
    std::vector<Cand> cands;
    for (const fs::path& p : system_) {
        const std::string name = lower(p.filename().string());
        if (triedFonts_.contains(p.string() + "#" + std::to_string(block))) continue;   // already tried for this block of characters
        int score = 9;
        for (std::string_view h : hints) if (name.find(h) != std::string::npos) { score = 0; break; }
        if (score == 9) {
            if (name.find("notosans-regular") != std::string::npos || name.find("notosans[") != std::string::npos) score = 1;
            else if (name.find("dejavusans.ttf") != std::string::npos || name.find("freesans") != std::string::npos || name.find("unifont") != std::string::npos) score = 2;
            else if (name.find("symbols") != std::string::npos || name.find("symbola") != std::string::npos) score = 3;
            else if (name.find("noto") != std::string::npos && name.find("mono") == std::string::npos && name.find("serif") == std::string::npos) score = 4;
            else continue;   // unrelated fonts are not worth reading
        }
        // within a group, the plain weight first: a bold, italic or condensed file is a poor stand-in for ordinary text
        for (std::string_view w : {"bold", "italic", "oblique", "black", "thin", "light", "condensed", "semibold", "display", "extra"})
            if (name.find(w) != std::string::npos) { score += 5; break; }
        cands.push_back({score, &p});
    }
    std::ranges::stable_sort(cands, {}, &Cand::score);
    int tries = 0;
    for (const Cand& c : cands) {
        if (++tries > 12) break;
        triedFonts_.insert(c.path->string() + "#" + std::to_string(block));
        auto data = readFile(*c.path);
        if (!data) continue;
        auto face = std::make_unique<Face>();
        face->data.assign(data->begin(), data->end());
        auto* bytes = reinterpret_cast<const unsigned char*>(face->data.data());
        const int off = stbtt_GetFontOffsetForIndex(bytes, 0);
        if (off < 0 || !stbtt_InitFont(&face->info, bytes, off)) continue;
        if (stbtt_FindGlyphIndex(&face->info, static_cast<int>(cp)) == 0) continue;   // not this one (the file is dropped)
        face->scale = stbtt_ScaleForMappingEmToPixels(&face->info, role.px);
        stbtt_GetFontVMetrics(&face->info, &face->ascent, &face->descent, &face->lineGap);
        role.faces.push_back(std::move(face));
        role.blockFace[block] = static_cast<int>(role.faces.size()) - 1;
        return role.blockFace[block];
    }
    if (tries <= 12) role.blockFace[block] = -1;   // every candidate was tried: stop looking for this block
    return -1;
}

}  // namespace darksister
