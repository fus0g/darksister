// SPDX-License-Identifier: MIT
// pdfmarks - implementation of module darksister.pdfmarks.
module darksister.pdfmarks;
import std;
import darksister.pdf;
import darksister.util;

namespace fs = std::filesystem;

namespace darksister {
namespace {

constexpr float kNote = 14;
constexpr int kContext = 3;

std::string esc(std::string_view s) {
    std::string o;
    for (const char c : s) {
        if (c == '\\') o += "\\\\";
        else if (c == '\n') o += "\\n";
        else if (c == '\t') o += "\\t";
        else if (c != '\r') o += c;
    }
    return o;
}

std::string unesc(std::string_view s) {
    std::string o;
    for (std::size_t i = 0; i < s.size(); ++i) {
        if (s[i] != '\\' || i + 1 >= s.size()) { o += s[i]; continue; }
        const char c = s[++i];
        o += c == 'n' ? '\n' : c == 't' ? '\t' : c;
    }
    return o;
}

// words a..b joined by single spaces
std::string joined(const PdfText& t, int a, int b) {
    std::string s;
    for (int i = std::max(0, a); i <= std::min(b, t.wordCount() - 1); ++i) { if (!s.empty()) s += ' '; s += t.word(i).text; }
    return s;
}

std::vector<std::string> split(std::string_view s) {
    std::string plain(s);   // markings saved before ligatures were expanded in the page text
    for (const auto& [from, to] : {std::pair<std::string_view, std::string_view>{"\uFB00", "ff"}, {"\uFB01", "fi"}, {"\uFB02", "fl"}, {"\uFB03", "ffi"}, {"\uFB04", "ffl"}})
        for (std::size_t p = plain.find(from); p != std::string::npos; p = plain.find(from, p + to.size())) plain.replace(p, from.size(), to);
    std::vector<std::string> v;
    std::istringstream in{plain};
    for (std::string w; in >> w;) v.push_back(std::move(w));
    return v;
}

// Where the words of `m` are now: the occurrence whose surroundings match best, then the one closest to the old place.
std::optional<std::pair<int, int>> locate(const PdfText& t, const PdfMark& m) {
    const auto want = split(m.quote);
    const int n = static_cast<int>(want.size());
    if (n == 0) return std::nullopt;
    const auto before = split(m.before), after = split(m.after);
    const float oy = m.rects.empty() ? 0 : m.rects.front().y;
    std::optional<std::pair<int, int>> best;
    double bestScore = -1e30;
    for (int i = 0; i + n <= t.wordCount(); ++i) {
        bool same = true;
        for (int k = 0; k < n && same; ++k) same = t.word(i + k).text == want[static_cast<std::size_t>(k)];
        if (!same) continue;
        int context = 0;
        for (int k = 0; k < static_cast<int>(before.size()); ++k) if (const int j = i - 1 - k; j >= 0 && t.word(j).text == before[before.size() - 1 - static_cast<std::size_t>(k)]) ++context;
        for (int k = 0; k < static_cast<int>(after.size()); ++k) if (const int j = i + n + k; j < t.wordCount() && t.word(j).text == after[static_cast<std::size_t>(k)]) ++context;
        const double dist = std::abs(t.word(i).page - m.page) * 1000.0 + std::abs(t.word(i).y0 - oy);
        const double score = context * 1e6 - dist;
        if (score > bestScore) { bestScore = score; best = std::pair{i, i + n - 1}; }
    }
    return best;
}

}  // namespace

PdfMark* PdfMarks::find(int id) {
    const auto it = std::ranges::find(marks_, id, &PdfMark::id);
    return it == marks_.end() ? nullptr : &*it;
}

void PdfMarks::remember() {
    history_.push_back(marks_);
    if (history_.size() > 100) history_.erase(history_.begin());
}

int PdfMarks::addRange(PdfMark::Kind kind, std::uint32_t color, const PdfText& text, int a, int b) {
    if (text.wordCount() == 0) return 0;
    a = std::clamp(a, 0, text.wordCount() - 1);
    b = std::clamp(b, 0, text.wordCount() - 1);
    if (a > b) std::swap(a, b);
    remember();
    PdfMark m;
    m.kind = kind;
    m.id = next_++;
    m.color = color;
    m.rects = text.rangeRects(a, b);
    m.page = text.word(a).page;
    m.quote = joined(text, a, b);
    m.before = joined(text, a - kContext, a - 1);
    m.after = joined(text, b + 1, b + kContext);
    marks_.push_back(std::move(m));
    return marks_.back().id;
}

int PdfMarks::addBox(std::uint32_t color, int page, float x, float y, float w, float h) {
    remember();
    PdfMark m;
    m.kind = PdfMark::Kind::Box;
    m.id = next_++;
    m.color = color;
    m.page = page;
    m.rects = {{page, x, y, w, h}};
    marks_.push_back(std::move(m));
    return marks_.back().id;
}

int PdfMarks::addNote(std::uint32_t color, const PdfText& text, int page, float x, float y, std::string note) {
    remember();
    PdfMark m;
    m.kind = PdfMark::Kind::Note;
    m.id = next_++;
    m.color = color;
    m.page = page;
    m.rects = {{page, x, y, kNote, kNote}};
    m.note = std::move(note);
    if (const int w = text.wordAt(page, x, y, true); w >= 0) {
        m.quote = text.word(w).text;
        m.before = joined(text, w - kContext, w - 1);
        m.after = joined(text, w + 1, w + kContext);
        m.dx = x - text.word(w).x0;
        m.dy = y - text.word(w).y0;
    }
    marks_.push_back(std::move(m));
    return marks_.back().id;
}

void PdfMarks::setNote(int id, std::string note) {
    if (find(id)) { remember(); find(id)->note = std::move(note); }
}

void PdfMarks::setColor(int id, std::uint32_t color) {
    if (find(id)) { remember(); find(id)->color = color; }
}

void PdfMarks::remove(int id) {
    if (!find(id)) return;
    remember();
    std::erase_if(marks_, [&](const PdfMark& m) { return m.id == id; });
}

void PdfMarks::removeAll() {
    if (marks_.empty()) return;
    remember();
    marks_.clear();
}

bool PdfMarks::undo() {
    if (history_.empty()) return false;
    marks_ = std::move(history_.back());
    history_.pop_back();
    return true;
}

int PdfMarks::hit(int page, float x, float y) const {
    for (auto it = marks_.rbegin(); it != marks_.rend(); ++it) {
        if (it->orphan) continue;
        for (const auto& r : it->rects)
            if (r.page == page && x >= r.x && x <= r.x + r.w && y >= r.y && y <= r.y + r.h) return it->id;
    }
    return 0;
}

bool PdfMarks::reanchor(const PdfText& text) {
    bool changed = false;
    for (PdfMark& m : marks_) {
        if (m.quote.empty()) continue;   // boxes stay where they were drawn
        const auto at = locate(text, m);
        if (!at) { changed |= !m.orphan; m.orphan = true; continue; }
        std::vector<PdfText::Hit> rects;
        if (m.kind == PdfMark::Kind::Note) {
            const auto& w = text.word(at->first);
            rects = {{w.page, w.x0 + m.dx, w.y0 + m.dy, kNote, kNote}};
        } else rects = text.rangeRects(at->first, at->second);
        const bool moved = rects.size() != m.rects.size() || !std::ranges::equal(rects, m.rects, [](const auto& a, const auto& b) {
            return a.page == b.page && std::abs(a.x - b.x) < 0.5f && std::abs(a.y - b.y) < 0.5f && std::abs(a.w - b.w) < 0.5f;
        });
        changed |= moved || m.orphan;
        m.orphan = false;
        m.rects = std::move(rects);
        m.page = m.rects.front().page;
    }
    return changed;
}

// One block per marking:
//   mark <kind> <page> <rrggbb> <dx> <dy> <orphan>
//   r <page> <x> <y> <w> <h>
//   q|b|a|n <escaped text>
bool PdfMarks::load(const std::string& file) {
    clear();
    std::error_code ec;
    if (!fs::exists(file, ec)) return true;
    const auto text = readFile(file);
    if (!text) return false;
    std::istringstream in(*text);
    for (std::string line; std::getline(in, line);) {
        if (line.starts_with("mark ")) {
            std::istringstream f(line.substr(5));
            int kind = 0, orphan = 0;
            PdfMark m;
            f >> kind >> m.page >> std::hex >> m.color >> std::dec >> m.dx >> m.dy >> orphan;
            if (!f || kind < 0 || kind > 4) continue;
            m.kind = static_cast<PdfMark::Kind>(kind);
            m.orphan = orphan != 0;
            m.id = next_++;
            marks_.push_back(std::move(m));
        } else if (marks_.empty() || line.size() < 2) continue;
        else if (line.starts_with("r ")) {
            std::istringstream f(line.substr(2));
            PdfText::Hit h;
            f >> h.page >> h.x >> h.y >> h.w >> h.h;
            if (f) marks_.back().rects.push_back(h);
        } else if (line.starts_with("q ")) marks_.back().quote = unesc(std::string_view(line).substr(2));
        else if (line.starts_with("b ")) marks_.back().before = unesc(std::string_view(line).substr(2));
        else if (line.starts_with("a ")) marks_.back().after = unesc(std::string_view(line).substr(2));
        else if (line.starts_with("n ")) marks_.back().note = unesc(std::string_view(line).substr(2));
    }
    std::erase_if(marks_, [](const PdfMark& m) { return m.rects.empty(); });
    return true;
}

bool PdfMarks::save(const std::string& file) const {
    std::error_code ec;
    if (marks_.empty()) { fs::remove(file, ec); return true; }
    fs::create_directories(fs::path(file).parent_path(), ec);
    std::string out;
    for (const PdfMark& m : marks_) {
        out += std::format("mark {} {} {:06x} {} {} {}\n", static_cast<int>(m.kind), m.page, m.color, m.dx, m.dy, m.orphan ? 1 : 0);
        for (const auto& r : m.rects) out += std::format("r {} {} {} {} {}\n", r.page, r.x, r.y, r.w, r.h);
        for (const auto& [tag, value] : {std::pair<char, const std::string*>{'q', &m.quote}, {'b', &m.before}, {'a', &m.after}, {'n', &m.note}})
            if (!value->empty()) out += std::format("{} {}\n", tag, esc(*value));
    }
    return writeFile(file, out);
}

}  // namespace darksister
