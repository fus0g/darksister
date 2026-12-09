// SPDX-License-Identifier: MIT
// darksister.search — find text in the files under a folder (a project-wide "find in files"). Plain text, whole words or a regular
// expression; hidden folders, build output and binary files are skipped.
export module darksister.search;
import std;

export namespace darksister {

struct SearchOptions {
    bool matchCase = false, wholeWord = false, regex = false;
    std::size_t maxHits = 2000;
    std::size_t maxFileBytes = 4u << 20;
    int deadlineMs = 1500;                       // give up (and say so) after this long
    std::vector<std::string> extensions;         // ".tex", ".bib" ...; empty: every text file
};

struct SearchHit {
    std::string path;     // relative to the root, '/' separated
    int line = 0;         // 0-based
    int col = 0, len = 0; // byte range of the match in the line
    std::string text;     // the line, trimmed of leading blanks (col is relative to the untrimmed line)
};

struct SearchResult {
    std::vector<SearchHit> hits;
    bool truncated = false;    // stopped at maxHits or the deadline
    std::string error;         // an invalid regular expression
    int files = 0;             // files with at least one hit
};

SearchResult searchFiles(const std::filesystem::path& root, std::string_view needle, const SearchOptions& o = {});
// The matches in one line: byte offset and length of each.
std::vector<std::pair<int, int>> findInLine(std::string_view line, std::string_view needle, const SearchOptions& o, const std::regex* re = nullptr);

}  // namespace darksister
