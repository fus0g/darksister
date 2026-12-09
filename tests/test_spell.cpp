// SPDX-License-Identifier: MIT
// Tests for darksister.spell (needs hunspell; skipped without), darksister.search and the PDF text index parsing.
import std;
import darksister.search;
import darksister.spell;
#include "check.hpp"

using namespace darksister;
namespace fs = std::filesystem;

namespace {

void testSpell() {
    if (!SpellChecker::installed() || SpellChecker::languages().empty()) { std::println("spell: hunspell not installed, skipped"); return; }
    SpellChecker sp;
    const std::string lang = SpellChecker::defaultLanguage();
    if (!sp.start(lang, true)) { std::println("spell: cannot start, skipped"); return; }
    if (lang.starts_with("en")) {
        const std::string line = "Hello wrold of \\textbf{good} text";
        const auto& m = sp.check(line);
        CHECK(m.size() == 1);
        if (m.size() == 1) { CHECK(line.substr(static_cast<std::size_t>(m[0].col), static_cast<std::size_t>(m[0].len)) == "wrold"); }
        CHECK(sp.check("This line is fine").empty());
        const auto sug = sp.suggest("wrold");
        CHECK(!sug.empty() && std::ranges::contains(sug, std::string("world")));
        sp.ignore("wrold");
        CHECK(sp.check(line).empty());
    }
    sp.stop();
    CHECK(!sp.available());
}

void testSearch() {
    const fs::path d = fs::temp_directory_path() / "darksister_search_test";
    fs::remove_all(d);
    fs::create_directories(d / "sub");
    fs::create_directories(d / ".hidden");
    std::ofstream(d / "a.tex") << "Alpha beta\n  gamma Beta\nbetamax\n";
    std::ofstream(d / "sub" / "b.bib") << "@book{beta,\n}\n";
    std::ofstream(d / ".hidden" / "c.tex") << "beta\n";
    { std::ofstream f(d / "bin.dat", std::ios::binary); f.put('b'); f.put('\0'); f << "beta"; }

    SearchOptions o;
    auto r = searchFiles(d, "beta", o);
    CHECK(r.hits.size() == 4);   // a.tex: two words + betamax, b.bib: one
    o.wholeWord = true;
    r = searchFiles(d, "beta", o);
    CHECK(r.hits.size() == 3);
    o.matchCase = true;
    r = searchFiles(d, "beta", o);
    CHECK(r.hits.size() == 2);
    CHECK(r.files == 2);
    CHECK(r.hits[0].path == "a.tex" && r.hits[0].line == 0 && r.hits[0].col == 6);
    o = {};
    o.regex = true;
    r = searchFiles(d, "^\\s*gam+a", o);
    CHECK(r.hits.size() == 1 && r.hits[0].text.starts_with("gamma"));
    r = searchFiles(d, "(", o);
    CHECK(!r.error.empty());
    o = {};
    o.extensions = {".bib"};
    CHECK(searchFiles(d, "beta", o).hits.size() == 1);
    CHECK(findInLine("aXbxc", "x", SearchOptions{}).size() == 2);
    fs::remove_all(d);
}

}  // namespace

void runSpellTests() {
    testSearch();
    testSpell();
}
