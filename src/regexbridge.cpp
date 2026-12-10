// SPDX-License-Identifier: MIT
// A plain (non-module) translation unit around std::regex: GCC 15 cannot instantiate the regex algorithms from `import std`.
#include <memory>
#include <regex>
#include <string>
#include <string_view>
#include <vector>

namespace darksister::rx {

struct Found { int pos, len; std::string repl; };

std::shared_ptr<void> compile(const std::string& pattern, bool icase, std::string& error) {
    try {
        auto flags = std::regex::ECMAScript;
        if (icase) flags |= std::regex::icase;
        return std::make_shared<std::regex>(pattern, flags);
    } catch (const std::regex_error& e) {
        error = e.what();
        return nullptr;
    }
}

void findAll(const void* re, std::string_view line, const std::string& format, bool wantRepl, std::size_t limit, std::vector<Found>& out) {
    const std::string s(line);
    const auto& r = *static_cast<const std::regex*>(re);
    for (auto it = std::sregex_iterator(s.begin(), s.end(), r), end = std::sregex_iterator(); it != end; ++it) {
        if (it->length() == 0) continue;
        out.push_back({static_cast<int>(it->position()), static_cast<int>(it->length()), wantRepl ? it->format(format) : std::string()});
        if (out.size() >= limit) break;
    }
}

}  // namespace darksister::rx
