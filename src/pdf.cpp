// SPDX-License-Identifier: MIT
// pdf - implementation of module darksister.pdf.
module;
#include <unistd.h>
module darksister.pdf;
import std;
import darksister.draw;
import darksister.geometry;
import darksister.image;
import darksister.pictures;
import darksister.process;
import darksister.util;
import darksister.widgets;

namespace fs = std::filesystem;

namespace darksister {

bool pdfToolsAvailable() { return findExecutable("pdftoppm") && findExecutable("pdfinfo"); }

namespace {

// P6 PPM (what pdftoppm writes) to a premultiplied RGBA picture.
std::optional<Image> decodePpm(const std::string& data) {
    std::size_t i = 0;
    auto token = [&]() -> std::string {
        for (;;) {
            while (i < data.size() && std::isspace(static_cast<unsigned char>(data[i])) != 0) ++i;
            if (i < data.size() && data[i] == '#') { while (i < data.size() && data[i] != '\n') ++i; continue; }
            break;
        }
        const std::size_t a = i;
        while (i < data.size() && std::isspace(static_cast<unsigned char>(data[i])) == 0) ++i;
        return data.substr(a, i - a);
    };
    if (token() != "P6") return std::nullopt;
    const int w = std::atoi(token().c_str()), h = std::atoi(token().c_str());
    const int maxv = std::atoi(token().c_str());
    ++i;   // the single whitespace after the header
    if (w <= 0 || h <= 0 || maxv != 255 || w > 20000 || h > 20000) return std::nullopt;
    const std::size_t need = static_cast<std::size_t>(w) * static_cast<std::size_t>(h) * 3;
    if (data.size() < i + need) return std::nullopt;
    Image img;
    img.w = w; img.h = h;
    img.rgba.resize(static_cast<std::size_t>(w) * static_cast<std::size_t>(h) * 4);
    const auto* src = reinterpret_cast<const std::uint8_t*>(data.data()) + i;
    for (std::size_t k = 0, n = static_cast<std::size_t>(w) * static_cast<std::size_t>(h); k < n; ++k) {
        img.rgba[k * 4] = src[k * 3]; img.rgba[k * 4 + 1] = src[k * 3 + 1]; img.rgba[k * 4 + 2] = src[k * 3 + 2]; img.rgba[k * 4 + 3] = 255;
    }
    return img;
}

int quantise(int px) { return std::clamp((px + 31) / 32 * 32, 64, 2400); }

}  // namespace

std::expected<void, std::string> PdfPages::open(const std::string& path) {
    if (!pdfToolsAvailable()) return std::unexpected("PDF preview needs poppler-utils (pdfinfo and pdftoppm)");
    ProcessOptions o;
    o.argv = {"pdfinfo", "-f", "1", "-l", "100000", path};
    o.mergeStderr = false;
    const auto r = Process::runCapture(o, 15000);
    if (r.exitCode != 0 || !r.error.empty()) return std::unexpected("cannot read " + path);
    std::vector<std::pair<float, float>> sizes;
    std::istringstream in(r.output);
    std::string line;
    while (std::getline(in, line)) {
        // "Page    1 size:  595.276 x 841.89 pts (A4)"
        if (!line.starts_with("Page ")) continue;
        const auto sz = line.find(" size:");
        if (sz == std::string::npos) continue;
        float w = 0, h = 0;
        if (std::sscanf(line.c_str() + sz + 6, "%f x %f", &w, &h) == 2 && w > 0 && h > 0) sizes.emplace_back(w, h);
    }
    if (sizes.empty()) return std::unexpected("the PDF has no pages");
    const bool same = path == path_;
    cancelAll();
    if (same) for (auto& [p, e] : entries_) e.stale = true;
    else entries_.clear();
    path_ = path;
    sizes_ = std::move(sizes);
    ++generation_;
    return {};
}

void PdfPages::cancelAll() {
    for (auto& j : jobs_) {
        if (j.proc) j.proc->terminate(true);
        std::error_code ec;
        fs::remove(j.outRoot + ".ppm", ec);
    }
    jobs_.clear();   // ~Process reaps the children
    queue_.clear();
}

void PdfPages::close() {
    cancelAll();
    path_.clear();
    sizes_.clear();
    entries_.clear();
    if (!tmpDir_.empty()) { std::error_code ec; fs::remove_all(tmpDir_, ec); tmpDir_.clear(); }
}

// Starts a render of the page at this width. An older render of the same page (another width) is dropped: nobody wants it any more.
void PdfPages::request(int page, int px, bool preview) {
    for (std::size_t i = 0; i < jobs_.size();) {
        if (jobs_[i].page == page && jobs_[i].px != px) {
            jobs_[i].proc->terminate(true);
            std::error_code ec;
            fs::remove(jobs_[i].outRoot + ".ppm", ec);
            jobs_.erase(jobs_.begin() + static_cast<std::ptrdiff_t>(i));
        } else ++i;
    }
    std::erase_if(queue_, [&](const Want& w) { return w.page == page; });
    queue_.push_back({page, px, preview});
    startNext();
}

// A sheet is drawn from the newest picture of the page, scaled to the size on screen, so a changing size never shows a blank sheet.
// What decides when to render again:
//  - no picture yet: at once. Wide pages first get a quarter-area preview (a few milliseconds), then the full one;
//  - a recompiled document (stale) or a preview still on screen: at once;
//  - another width: only after it stayed the same for 140 ms (dragging a divider asks for a new width every frame, and starting a
//    process for each would starve the editor), and only when the picture would look soft: more than 5% too small, or less than
//    55% of the size on screen drawn down.
std::optional<PdfPages::Shown> PdfPages::get(PictureCache& cache, int page, int px) {
    if (page < 0 || page >= count()) return std::nullopt;
    px = quantise(px);
    Entry& e = entries_[page];
    const bool have = e.key != 0 && cache.has(e.key);
    const bool inFlightOrQueued = std::ranges::any_of(jobs_, [&](const Job& j) { return j.page == page; }) || std::ranges::any_of(queue_, [&](const Want& w) { return w.page == page; });
    const auto now = Clock::now();
    if (!have) {
        const bool exact = std::ranges::any_of(jobs_, [&](const Job& j) { return j.page == page && !j.preview; }) || std::ranges::any_of(queue_, [&](const Want& w) { return w.page == page && !w.preview; });
        if (!inFlightOrQueued) {
            if (px >= 640) request(page, quantise(px / 2), true);   // the quick look first
            queue_.push_back({page, px, false});
            startNext();
        } else if (!exact) { queue_.push_back({page, px, false}); startNext(); }
    } else {
        const bool soft = e.px < px * 100 / 105 || e.px * 55 / 100 > px;
        if (e.stale || e.preview) {
            const bool wanted = std::ranges::any_of(jobs_, [&](const Job& j) { return j.page == page && j.px == px; }) || std::ranges::any_of(queue_, [&](const Want& w) { return w.page == page && w.px == px; });
            if (!wanted) request(page, px, false);
        } else if (soft) {
            if (e.wantPx != px) { e.wantPx = px; e.wantSince = now; }
            const auto ready = e.wantSince + std::chrono::milliseconds(140);
            if (now >= ready) {
                const bool wanted = std::ranges::any_of(jobs_, [&](const Job& j) { return j.page == page && j.px == px; }) || std::ranges::any_of(queue_, [&](const Want& w) { return w.page == page && w.px == px; });
                if (!wanted) request(page, px, false);
            } else settleUntil_ = std::max(settleUntil_, ready);
        } else e.wantPx = 0;
    }
    if (!have) return std::nullopt;
    return Shown{e.key, e.w, e.h};
}

void PdfPages::startNext() {
    while (jobs_.size() < 2 && !queue_.empty()) {
        const Want w = queue_.front();
        queue_.pop_front();
        if (tmpDir_.empty()) {
            const char* run = std::getenv("XDG_RUNTIME_DIR");
            std::error_code ec;
            const fs::path base = run && *run ? fs::path(run) : fs::temp_directory_path(ec);
            tmpDir_ = (base / std::format("darksister-pdf-{}", static_cast<long>(::getpid()))).string();
            fs::create_directories(tmpDir_, ec);
        }
        const auto [wPt, hPt] = sizes_.at(static_cast<std::size_t>(w.page));
        (void)hPt;
        const double dpi = std::clamp(static_cast<double>(w.px) / (static_cast<double>(wPt) / 72.0), 20.0, 800.0);
        Job j;
        j.page = w.page; j.px = w.px; j.preview = w.preview;
        j.outRoot = std::format("{}/p{}-{}", tmpDir_, w.page, nextKey_++);
        ProcessOptions o;
        o.argv = {"pdftoppm", "-r", std::format("{:.2f}", dpi), "-f", std::to_string(w.page + 1), "-l", std::to_string(w.page + 1), "-singlefile", path_, j.outRoot};
        o.mergeStderr = false;
        o.niceLevel = 4;   // the editor stays responsive while pages render
        j.proc = std::make_unique<Process>();
        if (!j.proc->start(o)) continue;
        jobs_.push_back(std::move(j));
    }
}

bool PdfPages::poll(PictureCache& cache) {
    bool changed = false;
    for (std::size_t i = 0; i < jobs_.size();) {
        Job& j = jobs_[i];
        const auto code = j.proc->tryWait();
        if (!code) { ++i; continue; }
        const std::string file = j.outRoot + ".ppm";
        if (*code == 0) {
            if (auto data = readFile(file)) {
                if (auto img = decodePpm(*data); img && !(j.preview && entries_[j.page].key && !entries_[j.page].preview && !entries_[j.page].stale && entries_[j.page].px >= j.px)) {   // a late preview must not replace the full picture
                    Entry& e = entries_[j.page];
                    if (e.key) cache.erase(e.key);
                    e.key = nextKey_++ | (owner_ << 48);
                    e.px = j.px; e.w = img->w; e.h = img->h; e.stale = false; e.preview = j.preview; e.wantPx = 0;
                    cache.put(e.key, std::move(*img));
                    changed = true;
                }
            }
        }
        std::error_code ec;
        fs::remove(file, ec);
        jobs_.erase(jobs_.begin() + static_cast<std::ptrdiff_t>(i));
    }
    startNext();
    return changed;
}

void PdfPages::trim(PictureCache& cache, const std::vector<int>& keep) {
    std::erase_if(queue_, [&](const Want& w) { return !std::ranges::contains(keep, w.page); });
    for (auto it = entries_.begin(); it != entries_.end();) {
        if (!std::ranges::contains(keep, it->first)) {
            if (it->second.key) cache.erase(it->second.key);
            it = entries_.erase(it);
        } else ++it;
    }
}

// ------------------------------------------------------------------ view

void PdfView::layout(const PdfPages& doc, const Rect& r, float scale) {
    area = r;
    scale_ = scale;
    placed_.clear();
    const float pad = 16 * scale;
    const float pageW = std::max(32.0f, (r.w - 2 * pad) * zoom);
    contentW_ = std::max(r.w, pageW + 2 * pad);
    float y = pad;
    for (int i = 0; i < doc.count(); ++i) {
        const auto [wPt, hPt] = doc.sizePt(i);
        const float h = std::round(pageW * hPt / wPt);
        placed_.push_back({{std::round((contentW_ - pageW) / 2), y, std::round(pageW), h}, wPt, hPt});
        y += h + gap();
    }
    contentH_ = y - gap() + pad;
    clamp();
}

std::vector<PdfView::PageBox> PdfView::visible() const {
    std::vector<PageBox> v;
    for (std::size_t i = 0; i < placed_.size(); ++i) {
        const Rect& c = placed_[i].r;
        const Rect s{area.x + c.x - scrollX, area.y + c.y - scroll, c.w, c.h};
        if (s.bottom() > area.y && s.y < area.bottom() && s.right() > area.x && s.x < area.right()) v.push_back({static_cast<int>(i), s});
    }
    return v;
}

namespace {
Rect intersect(const Rect& a, const Rect& b) {
    const float x0 = std::max(a.x, b.x), y0 = std::max(a.y, b.y), x1 = std::min(a.right(), b.right()), y1 = std::min(a.bottom(), b.bottom());
    return {x0, y0, std::max(0.0f, x1 - x0), std::max(0.0f, y1 - y0)};
}
}  // namespace

void PdfView::draw(ui::Painter& p, PdfPages& doc, PictureCache& cache, const Color& canvas, const std::vector<Mark>& marks) {
    p.fill(area, canvas);
    std::vector<int> keep;
    for (const PageBox& pb : visible()) {
        keep.push_back(pb.page);
        const Rect vis = intersect(pb.r, area);
        if (vis.w <= 0 || vis.h <= 0) continue;
        p.fill(vis, Color::rgb(0xffffff));
        const auto shown = doc.get(cache, pb.page, static_cast<int>(pb.r.w));
        bool drawn = false;
        if (shown) {
            if (const auto reg = cache.region(shown->key)) {
                // crop the picture to the visible part of the sheet
                const float fx0 = (vis.x - pb.r.x) / pb.r.w, fx1 = (vis.right() - pb.r.x) / pb.r.w;
                const float fy0 = (vis.y - pb.r.y) / pb.r.h, fy1 = (vis.bottom() - pb.r.y) / pb.r.h;
                const float du = reg->u1 - reg->u0, dv = reg->v1 - reg->v0;
                p.dl.image(vis.x, vis.y, vis.w, vis.h, reg->u0 + du * fx0, reg->v0 + dv * fy0, reg->u0 + du * fx1, reg->v0 + dv * fy1);
                drawn = true;
            }
        }
        if (!drawn) p.labelCenter(pb.r.x + pb.r.w / 2, std::max(pb.r.y, area.y), std::min(pb.r.h, area.bottom() - std::max(pb.r.y, area.y)), "Rendering...", Color::rgb(0x8a8e98));
        for (const Mark& m : marks) {
            if (m.page != pb.page) continue;
            const float sx = pb.r.w / placed_[static_cast<std::size_t>(pb.page)].wPt, sy = pb.r.h / placed_[static_cast<std::size_t>(pb.page)].hPt;
            const Rect mr = intersect({pb.r.x + m.x * sx, pb.r.y + m.y * sy, m.w * sx, m.h * sy}, area);
            p.fill(mr, m.color, 2 * scale_);
        }
    }
    doc.trim(cache, [&] { std::vector<int> k = keep; for (const int q : keep) { if (q > 0) k.push_back(q - 1); if (q + 1 < doc.count()) k.push_back(q + 1); } return k; }());
    if (maxScroll() > 0) p.scrollbar(ui::scrollThumb(area.right() - 9 * scale_, 5 * scale_, area.y, area.h, contentH_, scroll, maxScroll(), 24 * scale_));
    if (const Rect t = trackX(); maxScrollX() > 0) p.scrollbar(ui::scrollThumbH(t.y, t.h, t.x, t.w, contentW_, scrollX, maxScrollX(), 24 * scale_));
}

PdfView::PagePoint PdfView::pointAt(const PdfPages& doc, float px, float py) const {
    (void)doc;
    for (const PageBox& pb : visible())
        if (pb.r.contains(px, py)) {
            const auto& pl = placed_[static_cast<std::size_t>(pb.page)];
            return {pb.page, (px - pb.r.x) / pb.r.w * pl.wPt, (py - pb.r.y) / pb.r.h * pl.hPt};
        }
    return {};
}

void PdfView::scrollToPoint(int page, float yPt) {
    if (page < 0 || page >= static_cast<int>(placed_.size())) return;
    const auto& pl = placed_[static_cast<std::size_t>(page)];
    scroll = pl.r.y + yPt / pl.hPt * pl.r.h - area.h / 3;
    clamp();
}

int PdfView::currentPage() const {
    const float mid = scroll + area.h / 2;
    int best = 0;
    for (std::size_t i = 0; i < placed_.size(); ++i) {
        if (placed_[i].r.y <= mid) best = static_cast<int>(i);
    }
    return best;
}

void PdfView::zoomBy(float factor, float anchorX, float anchorY) {
    const float nz = std::clamp(zoom * factor, 0.25f, 5.0f);
    const float ratio = nz / zoom;
    const float ay = anchorY - area.y, ax = anchorX - area.x;
    scroll = (scroll + ay) * ratio - ay;
    scrollX = (scrollX + ax) * ratio - ax;
    zoom = nz;
}


// ------------------------------------------------------------------------------------------------ text search

namespace {

std::string unescapeXml(std::string_view s) {
    std::string o;
    for (std::size_t i = 0; i < s.size(); ++i) {
        if (s[i] == '&') {
            const auto semi = s.find(';', i);
            if (semi != std::string_view::npos && semi - i < 8) {
                const std::string_view e = s.substr(i + 1, semi - i - 1);
                if (e == "amp") { o += '&'; i = semi; continue; }
                if (e == "lt") { o += '<'; i = semi; continue; }
                if (e == "gt") { o += '>'; i = semi; continue; }
                if (e == "quot") { o += '"'; i = semi; continue; }
                if (e == "apos" || e == "#39") { o += '\''; i = semi; continue; }
                if (e.size() > 1 && e[0] == '#') {
                    const char32_t cp = static_cast<char32_t>(e[1] == 'x' ? std::strtoul(std::string(e.substr(2)).c_str(), nullptr, 16) : std::strtoul(std::string(e.substr(1)).c_str(), nullptr, 10));
                    if (cp < 0x80) o += static_cast<char>(cp);
                    else if (cp < 0x800) { o += static_cast<char>(0xC0 | (cp >> 6)); o += static_cast<char>(0x80 | (cp & 0x3F)); }
                    else if (cp < 0x10000) { o += static_cast<char>(0xE0 | (cp >> 12)); o += static_cast<char>(0x80 | ((cp >> 6) & 0x3F)); o += static_cast<char>(0x80 | (cp & 0x3F)); }
                    else { o += static_cast<char>(0xF0 | (cp >> 18)); o += static_cast<char>(0x80 | ((cp >> 12) & 0x3F)); o += static_cast<char>(0x80 | ((cp >> 6) & 0x3F)); o += static_cast<char>(0x80 | (cp & 0x3F)); }
                    i = semi;
                    continue;
                }
            }
        }
        o += s[i];
    }
    return o;
}

float attr(std::string_view tag, std::string_view name) {
    const std::string key = std::string(name) + "=\"";
    const auto p = tag.find(key);
    return p == std::string_view::npos ? 0.0f : static_cast<float>(std::atof(std::string(tag.substr(p + key.size(), 24)).c_str()));
}

}  // namespace

bool PdfText::load(const std::string& path) {
    words_.clear();
    path_.clear();
    ProcessOptions o;
    o.argv = {"pdftotext", "-bbox", path, "-"};
    o.mergeStderr = false;
    const auto r = Process::runCapture(o, 20000);
    if (!r.error.empty() || r.exitCode != 0) return false;
    parse(r.output);
    path_ = path;
    return true;
}

namespace {

// Typeset ligatures as the letters they stand for, so that copied and searched text is ordinary text.
std::string expandLigatures(std::string s) {
    constexpr std::pair<std::string_view, std::string_view> kLig[] = {{"\uFB00", "ff"}, {"\uFB01", "fi"}, {"\uFB02", "fl"}, {"\uFB03", "ffi"}, {"\uFB04", "ffl"}};
    for (const auto& [from, to] : kLig)
        for (std::size_t p = s.find(from); p != std::string::npos; p = s.find(from, p + to.size())) s.replace(p, from.size(), to);
    return s;
}

// ---- page layout. `pdftotext` reports a two-column page row by row, both columns in one line, so the reading order is worked out
// here: a vertical strip that (almost) no row has a word on separates two columns, rows are cut there, and a row that does cross it
// (a title, a wide heading) divides the columns into bands read one after the other. The space between the columns can be hardly
// wider than the space between two words, so it is found from all the rows together and not row by row.
using Word = PdfText::Word;
using Row = std::vector<Word>;   // words on one baseline, left to right
struct Line { std::vector<Word> words; float x0 = 0, y0 = 0, x1 = 0, y1 = 0, h = 0; int block = 0; };

float median(std::vector<float> v) {
    if (v.empty()) return 0;
    std::ranges::nth_element(v, v.begin() + static_cast<std::ptrdiff_t>(v.size() / 2));
    return v[v.size() / 2];
}
bool onOneLine(const Word& a, const Word& b) { return std::min(a.y1, b.y1) - std::max(a.y0, b.y0) > 0.5f * std::min(a.y1 - a.y0, b.y1 - b.y0); }
float heightOf(const Row& r) {
    std::vector<float> hs;
    for (const auto& w : r) hs.push_back(w.y1 - w.y0);
    return median(std::move(hs));
}

std::vector<Row> rowsOf(std::vector<Word> words) {
    std::ranges::stable_sort(words, [](const Word& a, const Word& b) { return a.y0 + a.y1 < b.y0 + b.y1; });
    std::vector<Row> out;
    for (auto& w : words) {
        if (out.empty() || !onOneLine(out.back().front(), w)) out.emplace_back();
        out.back().push_back(std::move(w));
    }
    for (auto& r : out) std::ranges::stable_sort(r, {}, &Word::x0);
    return out;
}

// The rows of one column (or of one full-width element), as lines from top to bottom.
void emitBlock(std::vector<Row> rows, std::vector<Line>& out, int& block) {
    if (rows.empty()) return;
    // group again within the column: across the page, a line of the other column a few points off could take some of its words
    std::vector<Word> words;
    for (auto& r : rows) std::ranges::move(r, std::back_inserter(words));
    for (auto& r : rowsOf(std::move(words))) {
        Line l{{}, r.front().x0, r.front().y0, r.front().x1, r.front().y1, heightOf(r), block};
        for (const auto& w : r) { l.x1 = std::max(l.x1, w.x1); l.y0 = std::min(l.y0, w.y0); l.y1 = std::max(l.y1, w.y1); }
        l.words = std::move(r);
        out.push_back(std::move(l));
    }
    ++block;
}

// The index of the first word right of a gap that lets the strip [x, x + gap] through, or -1 when a word stands on the strip.
int openAt(const Row& r, float x, float gap) {
    std::size_t i = 0;
    while (i < r.size() && r[i].x1 <= x) ++i;
    return i == r.size() || r[i].x0 >= x + gap ? static_cast<int>(i) : -1;
}

void orderRows(std::vector<Row> rows, std::vector<Line>& out, int& block, int depth) {
    if (rows.size() < 4 || depth > 3) { emitBlock(std::move(rows), out, block); return; }
    float left = 1e9f, right = -1e9f;
    std::vector<float> heights, edges;
    for (const auto& r : rows) {
        heights.push_back(heightOf(r));
        for (const auto& w : r) { left = std::min(left, w.x0); right = std::max(right, w.x1); edges.push_back(w.x1 + 0.01f); }
    }
    std::ranges::sort(edges);
    edges.erase(std::unique(edges.begin(), edges.end(), [](float a, float b) { return b - a < 0.5f; }), edges.end());
    const float h = median(std::move(heights)), gap = 0.5f * h, width = right - left;
    float gutter = 0;
    int bestCross = std::numeric_limits<int>::max();
    float bestOff = 1e9f;
    for (const float x : edges) {
        const float off = std::abs(x - (left + right) / 2);
        if (off > 0.3f * width) continue;
        int cross = 0;
        // each side of a gutter is a text column only when it is wide and its lines mostly fill it (not the labels of a list)
        struct Side { float a = 1e9f, b = -1e9f; std::vector<float> widths; } sides[2];
        for (const auto& r : rows) {
            const int cut = openAt(r, x, gap);
            if (cut < 0) { ++cross; continue; }
            for (int s = 0; s < 2; ++s) {
                const int from = s ? cut : 0, to = s ? static_cast<int>(r.size()) : cut;
                if (from >= to) continue;
                Side& side = sides[s];
                const float a = r[static_cast<std::size_t>(from)].x0, b = r[static_cast<std::size_t>(to - 1)].x1;
                side.a = std::min(side.a, a); side.b = std::max(side.b, b); side.widths.push_back(b - a);
            }
        }
        if (cross * 3 > static_cast<int>(rows.size()) || cross > bestCross || (cross == bestCross && off >= bestOff)) continue;
        auto column = [&](const Side& s) { return s.widths.size() >= 4 && s.b - s.a >= 0.25f * width && median(s.widths) >= 0.45f * (s.b - s.a); };
        if (!column(sides[0]) || !column(sides[1])) continue;
        gutter = x; bestCross = cross; bestOff = off;
    }
    if (bestCross == std::numeric_limits<int>::max()) { emitBlock(std::move(rows), out, block); return; }
    std::vector<Row> l, r, across;
    auto band = [&] {
        orderRows(std::exchange(l, {}), out, block, depth + 1);
        orderRows(std::exchange(r, {}), out, block, depth + 1);
    };
    for (auto& row : rows) {
        int cut = openAt(row, gutter, gap);
        if (cut < 0)   // a line that runs into the gutter still has its columns apart next to it
            for (std::size_t i = 1; i < row.size() && cut < 0; ++i)
                if (const float from = row[i - 1].x1, to = row[i].x0; to - from >= gap && to - from >= 0.5f * heightOf(row) && from < gutter + h && to > gutter - h) cut = static_cast<int>(i);
        if (cut < 0) { if (!l.empty() || !r.empty()) band(); across.push_back(std::move(row)); continue; }
        emitBlock(std::exchange(across, {}), out, block);
        const auto mid = row.begin() + cut;
        if (mid != row.begin()) l.emplace_back(std::make_move_iterator(row.begin()), std::make_move_iterator(mid));
        if (mid != row.end()) r.emplace_back(std::make_move_iterator(mid), std::make_move_iterator(row.end()));
    }
    band();
    emitBlock(std::move(across), out, block);
}

// Puts the words of each page into reading order and marks where lines and paragraphs begin.
void layoutWords(std::vector<Word>& words) {
    std::vector<Word> out;
    out.reserve(words.size());
    int lineNo = 0, block = 0;
    Line prev;
    float prevLeft = 0, prevRight = 0;
    bool first = true;
    for (std::size_t i = 0; i < words.size();) {
        std::size_t j = i;
        while (j < words.size() && words[j].page == words[i].page) ++j;
        std::vector<Line> lines;
        const std::vector<Word> page(words.begin() + static_cast<std::ptrdiff_t>(i), words.begin() + static_cast<std::ptrdiff_t>(j));
        orderRows(rowsOf(page), lines, block, 0);
        std::map<int, std::pair<float, float>> extent;   // block -> left and right edge
        std::vector<float> pitches;
        for (std::size_t k = 0; k < lines.size(); ++k) {
            auto [it, added] = extent.try_emplace(lines[k].block, lines[k].x0, lines[k].x1);
            if (!added) { it->second.first = std::min(it->second.first, lines[k].x0); it->second.second = std::max(it->second.second, lines[k].x1); }
            if (k > 0 && lines[k - 1].block == lines[k].block && lines[k].y0 > lines[k - 1].y0) pitches.push_back(lines[k].y0 - lines[k - 1].y0);
        }
        const float pitch = median(std::move(pitches));
        for (auto& l : lines) {
            const auto [left, right] = extent[l.block];
            bool para = first;
            if (!first) {
                const float h = std::max(1.0f, std::min(l.h, prev.h));
                const bool shortPrev = prev.x1 < prevRight - 2.0f * h;
                const std::string& end = prev.words.back().text;
                const bool sentence = !end.empty() && std::string_view(".?!:").contains(end.back());
                const float indent = (l.x0 - left) - (prev.x0 - prevLeft);
                const bool broken = end.size() > 1 && end.ends_with('-');   // a word goes on in this line
                // from something spanning the page into a column (or back): the widths differ, two columns of one text do not
                const float wide = right - left, before = prevRight - prevLeft;
                para = !broken && ((l.block != prev.block && std::abs(wide - before) > 0.15f * std::max(wide, before))
                       || std::abs(l.h - prev.h) > 0.12f * h                                       // another size: a heading, a caption
                       || (l.block == prev.block && pitch > 0 && l.y0 - prev.y0 > 1.35f * pitch && l.y0 - prev.y1 > 0.3f * h)   // space above
                       || (std::abs(indent) > 0.7f * h && (shortPrev || sentence))                 // indented, or back out after a list item
                       || (shortPrev && sentence));                                                // the last line of a paragraph
            }
            first = false;
            prevLeft = left; prevRight = right;
            prev = l;
            for (auto& w : l.words) { w.line = lineNo; w.para = para; para = false; out.push_back(std::move(w)); }
            ++lineNo;
        }
        i = j;
    }
    words = std::move(out);
}

bool lower(char c) { return c >= 'a' && c <= 'z'; }

}  // namespace

void PdfText::parse(std::string_view x) {
    words_.clear();
    int page = -1;
    for (std::size_t i = 0; (i = x.find('<', i)) != std::string_view::npos;) {
        const auto close = x.find('>', i);
        if (close == std::string_view::npos) break;
        const std::string_view tag = x.substr(i, close - i + 1);
        if (tag.starts_with("<page ")) ++page;
        else if (tag.starts_with("<word ")) {
            const auto end = x.find("</word>", close);
            if (end == std::string_view::npos) break;
            words_.push_back({page, attr(tag, "xMin"), attr(tag, "yMin"), attr(tag, "xMax"), attr(tag, "yMax"), expandLigatures(unescapeXml(x.substr(close + 1, end - close - 1)))});
            i = end + 7;
            continue;
        }
        i = close + 1;
    }
    layoutWords(words_);
}

int PdfText::wordAt(int page, float x, float y, bool nearest) const {
    int best = -1;
    float bestD = 1e30f;
    const auto onPage = std::ranges::equal_range(words_, page, {}, &Word::page);   // words are stored page by page
    for (auto i = static_cast<std::size_t>(onPage.begin() - words_.begin()), end = static_cast<std::size_t>(onPage.end() - words_.begin()); i < end; ++i) {
        const Word& w = words_[i];
        const float dx = std::max({w.x0 - x, 0.0f, x - w.x1}), dy = std::max({w.y0 - y, 0.0f, y - w.y1});
        if (dx == 0 && dy == 0) return static_cast<int>(i);
        const float d = dy * 8 + dx;   // the same line wins over a closer word above or below
        if (d < bestD) { bestD = d; best = static_cast<int>(i); }
    }
    return nearest ? best : -1;
}

std::vector<PdfText::Hit> PdfText::rangeRects(int a, int b) const {
    std::vector<Hit> out;
    if (words_.empty()) return out;
    a = std::clamp(a, 0, wordCount() - 1);
    b = std::clamp(b, 0, wordCount() - 1);
    if (a > b) std::swap(a, b);
    for (int i = a; i <= b; ++i) {
        const Word& w = words_[static_cast<std::size_t>(i)];
        if (i > a && words_[static_cast<std::size_t>(i - 1)].line == w.line) {
            Hit& h = out.back();
            const float y0 = std::min(h.y, w.y0), y1 = std::max(h.y + h.h, w.y1);
            h.w = w.x1 - h.x;
            h.y = y0;
            h.h = y1 - y0;
        } else out.push_back({w.page, w.x0, w.y0, w.x1 - w.x0, w.y1 - w.y0});
    }
    return out;
}

std::string PdfText::rangeText(int a, int b) const {
    std::string out;
    if (words_.empty()) return out;
    a = std::clamp(a, 0, wordCount() - 1);
    b = std::clamp(b, 0, wordCount() - 1);
    if (a > b) std::swap(a, b);
    for (int i = a; i <= b; ++i) {
        const Word& w = words_[static_cast<std::size_t>(i)];
        if (i > a) {
            const Word& p = words_[static_cast<std::size_t>(i - 1)];
            if (w.para) out += "\n\n";
            else if (p.line == w.line) {
                // small capitals and other changes of size split a word into pieces that touch
                if (w.x0 - p.x1 > 0.12f * std::max(p.y1 - p.y0, w.y1 - w.y0)) out += ' ';
            }
            else {   // the next line of the same paragraph
                std::size_t mark = 0;   // length of a hyphen the line ends with
                for (const std::string_view h : {"-", "\u2010", "\u00AD"}) if (p.text.size() > h.size() && p.text.ends_with(h)) mark = h.size();
                if (!mark) out += ' ';
                // "nor-" + "mally" is one word broken by the typesetter; "(D-" + "GPU)" and "max-of-" + "stages" keep their hyphen
                else if (!w.text.empty() && lower(w.text.front()) && p.text.find('-') >= p.text.size() - mark) out.resize(out.size() - mark);
            }
        }
        out += w.text;
    }
    return out;
}

std::pair<int, int> PdfText::lineRange(int i) const {
    if (words_.empty()) return {-1, -1};
    int a = std::clamp(i, 0, wordCount() - 1), b = a;
    while (a > 0 && words_[static_cast<std::size_t>(a - 1)].line == word(a).line) --a;
    while (b + 1 < wordCount() && words_[static_cast<std::size_t>(b + 1)].line == word(b).line) ++b;
    return {a, b};
}

std::pair<int, int> PdfText::paragraphRange(int i) const {
    if (words_.empty()) return {-1, -1};
    int a = std::clamp(i, 0, wordCount() - 1), b = a;
    while (a > 0 && !word(a).para) --a;
    while (b + 1 < wordCount() && !word(b + 1).para) ++b;
    return {a, b};
}

std::vector<PdfText::Hit> PdfText::search(std::string_view needle, bool matchCase, std::vector<int>* group) const {
    std::vector<Hit> out;
    if (needle.empty() || words_.empty()) return out;
    std::string hay;
    std::vector<std::size_t> starts;   // where each word begins in `hay`
    for (const auto& w : words_) { starts.push_back(hay.size()); hay += w.text; hay += ' '; }
    std::string nd(needle);
    auto fold = [&](std::string& s) { if (!matchCase) std::ranges::transform(s, s.begin(), [](unsigned char c) { return static_cast<char>(std::tolower(c)); }); };
    fold(hay);
    fold(nd);
    int m = 0;
    for (std::size_t p = hay.find(nd); p != std::string::npos; p = hay.find(nd, p + std::max<std::size_t>(1, nd.size())), ++m) {
        auto it = std::upper_bound(starts.begin(), starts.end(), p);
        std::size_t wi = static_cast<std::size_t>(it - starts.begin()) - 1;
        const std::size_t endPos = p + nd.size();
        for (; wi < words_.size() && starts[wi] < endPos; ++wi) {
            const Word& w = words_[wi];
            out.push_back({w.page, w.x0, w.y0, w.x1 - w.x0, w.y1 - w.y0});
            if (group) group->push_back(m);
        }
    }
    return out;
}

int PdfText::matchCount(std::string_view needle, bool matchCase) const {
    std::vector<int> g;
    search(needle, matchCase, &g);
    return g.empty() ? 0 : g.back() + 1;
}

}  // namespace darksister
