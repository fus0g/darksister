// SPDX-License-Identifier: MIT
// search - implementation of module darksister.search.
module darksister.search;
import std;

namespace fs = std::filesystem;

namespace darksister {

namespace {

bool isWord(unsigned char c) { return std::isalnum(c) != 0 || c == '_' || c >= 0x80; }

char lower(char c) { return static_cast<char>(std::tolower(static_cast<unsigned char>(c))); }

}  // namespace

std::vector<std::pair<int, int>> findInLine(std::string_view line, std::string_view needle, const SearchOptions& o, const std::regex* re) {
    std::vector<std::pair<int, int>> out;
    if (needle.empty()) return out;
    if (o.regex && re) {
        const std::string s(line);
        for (std::sregex_iterator it(s.begin(), s.end(), *re), end; it != end; ++it)
            if (it->length() > 0) out.emplace_back(static_cast<int>(it->position()), static_cast<int>(it->length()));
        return out;
    }
    for (std::size_t i = 0; i + needle.size() <= line.size();) {
        bool eq = true;
        for (std::size_t k = 0; k < needle.size() && eq; ++k) eq = o.matchCase ? line[i + k] == needle[k] : lower(line[i + k]) == lower(needle[k]);
        if (eq && o.wholeWord) {
            const bool before = i > 0 && isWord(static_cast<unsigned char>(line[i - 1]));
            const bool after = i + needle.size() < line.size() && isWord(static_cast<unsigned char>(line[i + needle.size()]));
            eq = !before && !after;
        }
        if (eq) { out.emplace_back(static_cast<int>(i), static_cast<int>(needle.size())); i += needle.size(); }
        else ++i;
    }
    return out;
}

SearchResult searchFiles(const fs::path& root, std::string_view needle, const SearchOptions& o) {
    SearchResult res;
    if (needle.empty()) return res;
    std::optional<std::regex> re;
    if (o.regex) {
        try { re.emplace(std::string(needle), o.matchCase ? std::regex::ECMAScript : std::regex::ECMAScript | std::regex::icase); }
        catch (const std::regex_error& e) { res.error = e.what(); return res; }
    }
    const auto start = std::chrono::steady_clock::now();
    std::error_code ec;
    std::vector<fs::path> files;
    for (auto it = fs::recursive_directory_iterator(root, fs::directory_options::skip_permission_denied, ec); it != fs::recursive_directory_iterator(); it.increment(ec)) {
        if (ec) break;
        const std::string name = it->path().filename().string();
        if (it->is_directory(ec)) {
            if (name.starts_with(".") || name == "build" || name == "node_modules" || name == "target") it.disable_recursion_pending();
            continue;
        }
        if (!it->is_regular_file(ec)) continue;
        if (!o.extensions.empty() && !std::ranges::contains(o.extensions, it->path().extension().string())) continue;
        if (it->file_size(ec) > o.maxFileBytes) continue;
        files.push_back(it->path());
        if (files.size() > 20000) { res.truncated = true; break; }
    }
    std::ranges::sort(files);
    for (const auto& f : files) {
        if (std::chrono::steady_clock::now() - start > std::chrono::milliseconds(o.deadlineMs)) { res.truncated = true; break; }
        std::ifstream in(f, std::ios::binary);
        if (!in) continue;
        std::string head(4096, '\0');
        in.read(head.data(), 4096);
        head.resize(static_cast<std::size_t>(in.gcount()));
        if (head.find('\0') != std::string::npos) continue;   // binary
        in.clear();
        in.seekg(0);
        const std::string rel = fs::relative(f, root, ec).generic_string();
        std::string line;
        int ln = 0;
        bool any = false;
        while (std::getline(in, line)) {
            if (!line.empty() && line.back() == '\r') line.pop_back();
            for (const auto& [col, len] : findInLine(line, needle, o, re ? &*re : nullptr)) {
                const std::size_t lead = std::min(line.find_first_not_of(" \t"), line.size());
                res.hits.push_back({rel, ln, col, len, line.substr(lead, 300)});
                if (!any) { any = true; ++res.files; }
                if (res.hits.size() >= o.maxHits) { res.truncated = true; return res; }
            }
            ++ln;
        }
    }
    return res;
}

}  // namespace darksister
