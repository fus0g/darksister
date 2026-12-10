// SPDX-License-Identifier: MIT
// Tests for the pure parts of darksister.git (line diff) and darksister.projsearch (globs, matcher, replace).
import std;
import darksister.git;
import darksister.projsearch;
#include "check.hpp"

using namespace darksister;

void runGitTests() {
    {   // diffLines
        const std::vector<std::string_view> a = {"a", "b", "c", "d"};
        const std::vector<std::string_view> b = {"a", "B", "c", "d", "e"};
        const auto h = git::diffLines(a, b);
        CHECK(h.size() == 2);
        if (h.size() == 2) {
            CHECK(h[0].newStart == 1 && h[0].newCount == 1 && h[0].oldCount == 1);
            CHECK(h[1].added() && h[1].newStart == 4);
        }
        CHECK(git::diffLines(a, a).empty());
        const std::vector<std::string_view> c = {"a", "d"};
        const auto r = git::diffLines(a, c);
        CHECK(r.size() == 1 && r[0].removed());
    }
    {   // globs
        CHECK(projsearch::globMatch("*.tex", "main.tex"));
        CHECK(!projsearch::globMatch("*.tex", "main.bib"));
        CHECK(projsearch::pathMatches("*.tex", "chapters/one.tex"));
        CHECK(projsearch::pathMatches("build", "build/out.pdf"));
    }
    {   // matcher: plain, case, word, regex
        projsearch::Options o; o.query = "hello";
        std::vector<projsearch::Hit> hits;
        projsearch::Matcher(o).findAll("Hello hello", hits);
        CHECK(hits.size() == 2);
        o.matchCase = true;
        projsearch::Matcher(o).findAll("Hello hello", hits);
        CHECK(hits.size() == 1 && hits[0].col == 6);
        o.matchCase = false; o.wholeWord = true;
        projsearch::Matcher(o).findAll("hellos hello", hits);
        CHECK(hits.size() == 1 && hits[0].col == 7);
        projsearch::Options r; r.query = "h(e)llo"; r.regex = true;
        projsearch::Matcher(r, "[$1]").findAll("say hello", hits, true);
        CHECK(hits.size() == 1 && hits[0].repl == "[e]");
        projsearch::Options bad; bad.query = "(unclosed"; bad.regex = true;
        CHECK(!projsearch::Matcher(bad).ok());
    }
    {   // replace in text
        projsearch::Options o; o.query = "a";
        int n = 0;
        const std::string out = projsearch::replaceInText("banana\nab\n", o, "X", nullptr, n);
        CHECK(out == "bXnXnX\nXb\n");
        CHECK(n == 4);
    }
}
