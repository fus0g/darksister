// SPDX-License-Identifier: MIT
// synctex - implementation of module darksister.synctex.
module darksister.synctex;
import std;
import darksister.image;
import darksister.util;

namespace darksister {

bool SyncTeX::load(const std::string& path) {
    clear();
    auto raw = readFile(path);
    if (!raw) return false;
    std::string text;
    if (path.ends_with(".gz")) {
        auto d = gunzip({reinterpret_cast<const std::uint8_t*>(raw->data()), raw->size()});
        if (!d) return false;
        text = std::move(*d);
    } else text = std::move(*raw);
    parse(text);
    if (records_.empty()) return false;
    loaded_ = path;
    return true;
}

namespace {

// "a,b:c,d:e,f,g" style fields: the number that starts at s (after trimming), advancing s past it.
double num(std::string_view& s) {
    double v = 0;
    const auto r = std::from_chars(s.data(), s.data() + s.size(), v);
    if (r.ec != std::errc()) return 0;
    s.remove_prefix(static_cast<std::size_t>(r.ptr - s.data()));
    return v;
}

}  // namespace

void SyncTeX::parse(std::string_view text) {
    int page = 1;
    unit_ = 1; mag_ = 1;
    auto scale = [&] { return unit_ / 65536.0 * (72.0 / 72.27) * mag_; };
    std::size_t pos = 0;
    while (pos < text.size()) {
        std::size_t nl = text.find('\n', pos);
        if (nl == std::string_view::npos) nl = text.size();
        std::string_view line = text.substr(pos, nl - pos);
        pos = nl + 1;
        if (!line.empty() && line.back() == '\r') line.remove_suffix(1);
        if (line.empty()) continue;
        if (line.starts_with("Input:")) {
            std::string_view r = line.substr(6);
            const auto colon = r.find(':');
            if (colon != std::string_view::npos) {
                int tag = 0;
                std::from_chars(r.data(), r.data() + colon, tag);
                files_[tag] = std::string(r.substr(colon + 1));
            }
            continue;
        }
        if (line.starts_with("Magnification:")) { std::string_view r = line.substr(14); mag_ = num(r) / 1000.0; if (mag_ <= 0) mag_ = 1; continue; }
        if (line.starts_with("Unit:")) { std::string_view r = line.substr(5); unit_ = num(r); if (unit_ <= 0) unit_ = 1; continue; }
        if (line[0] == '{') { std::string_view r = line.substr(1); page = static_cast<int>(num(r)); continue; }
        if (std::string_view("xkhvgr").find(line[0]) == std::string_view::npos) continue;
        // tag,line:x,y:w,h,d
        std::string_view r = line.substr(1);
        const int tag = static_cast<int>(num(r));
        if (r.empty() || r[0] != ',') continue;
        r.remove_prefix(1);
        const int ln = static_cast<int>(num(r));
        if (r.empty() || r[0] != ':') continue;
        r.remove_prefix(1);
        const double x = num(r);
        if (r.empty() || r[0] != ',') continue;
        r.remove_prefix(1);
        const double y = num(r);
        double w = 0, h = 0;
        if (!r.empty() && r[0] == ':') {
            r.remove_prefix(1);
            w = num(r);
            if (!r.empty() && r[0] == ',') { r.remove_prefix(1); h = num(r); }
        }
        const double sc = scale();
        SyncRecord rec;
        rec.file = tag; rec.line = ln; rec.page = page;
        rec.x = static_cast<float>(x * sc); rec.y = static_cast<float>(y * sc);
        rec.w = static_cast<float>(w * sc); rec.h = static_cast<float>(h * sc);
        records_.push_back(rec);
    }
}

std::optional<SyncPlace> SyncTeX::forward(const std::string& file, int line) const {
    if (records_.empty()) return std::nullopt;
    const std::string base = std::filesystem::path(file).filename().string();
    int tag = -1;
    for (const auto& [t, p] : files_)
        if (std::filesystem::path(p).filename().string() == base) { tag = t; break; }
    const SyncRecord* best = nullptr;
    int bestDiff = std::numeric_limits<int>::max();
    for (const SyncRecord& r : records_) {
        if (tag != -1 && r.file != tag) continue;
        const int d = std::abs(r.line - line);
        if (d < bestDiff) { bestDiff = d; best = &r; if (d == 0) break; }
    }
    if (!best) return std::nullopt;
    // a record's box hangs from its baseline: (x, y) is the left end of the baseline, so the box spans [y - h, y]
    return SyncPlace{best->page, best->x, std::max(0.0f, best->y - std::max(best->h, 10.0f)), std::max(best->w, 120.0f), std::max(best->h, 10.0f) + 3};
}

std::optional<SyncSource> SyncTeX::backward(int page, float x, float y) const {
    const SyncRecord* best = nullptr;
    float bestD = std::numeric_limits<float>::max();
    for (const SyncRecord& r : records_) {
        if (r.page != page) continue;
        const float dx = r.x - x, dy = (r.y - r.h / 2) - y;
        const float d = dx * dx + dy * dy * 4;   // lines matter more than columns
        if (d < bestD) { bestD = d; best = &r; }
    }
    if (!best) return std::nullopt;
    const auto it = files_.find(best->file);
    return SyncSource{it == files_.end() ? std::string() : it->second, best->line};
}

}  // namespace darksister
