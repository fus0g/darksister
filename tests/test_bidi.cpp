// SPDX-License-Identifier: MIT
// Tests for darksister.bidi: the Unicode conformance file BidiCharacterTest.txt (a sample of it is in tests/data; set
// DARKSISTER_BIDI_FULL to the whole official file to run all 91,707 cases), and a few hand-written cases.
import std;
import darksister.bidi;
#include "check.hpp"

using namespace darksister;

namespace {

std::vector<std::string> split(std::string_view s, char sep) {
    std::vector<std::string> out;
    std::size_t at = 0;
    while (true) {
        const auto next = s.find(sep, at);
        out.emplace_back(s.substr(at, next == std::string_view::npos ? std::string_view::npos : next - at));
        if (next == std::string_view::npos) break;
        at = next + 1;
    }
    return out;
}

std::vector<std::string> words(const std::string& s) {
    std::istringstream in(s);
    std::vector<std::string> out;
    for (std::string w; in >> w;) out.push_back(w);
    return out;
}

// Runs every case of a BidiCharacterTest file; returns {cases, failures}.
std::pair<int, int> runConformance(const std::string& path) {
    std::ifstream f(path);
    int cases = 0, failed = 0;
    for (std::string line; std::getline(f, line);) {
        if (line.empty() || line[0] == '#') continue;
        const auto fields = split(line, ';');
        if (fields.size() < 5) continue;
        std::vector<char32_t> text;
        for (const auto& w : words(fields[0])) text.push_back(static_cast<char32_t>(std::stoul(w, nullptr, 16)));
        const int dir = std::stoi(fields[1]);
        const BidiBase base = dir == 0 ? BidiBase::LeftToRight : dir == 1 ? BidiBase::RightToLeft : BidiBase::Auto;
        const int wantPara = std::stoi(fields[2]);
        const auto wantLevels = words(fields[3]);
        const auto wantOrder = words(fields[4]);
        const BidiResult r = resolveBidi(text, base);
        ++cases;
        bool ok = r.paragraphLevel == wantPara && wantLevels.size() == text.size();
        for (std::size_t i = 0; ok && i < text.size(); ++i)
            if (wantLevels[i] != "x" && std::stoi(wantLevels[i]) != r.levels[i]) ok = false;
        if (ok) {
            std::vector<int> order;
            for (const int idx : visualOrder(r.levels)) if (!r.removed[static_cast<std::size_t>(idx)]) order.push_back(idx);
            ok = order.size() == wantOrder.size();
            for (std::size_t i = 0; ok && i < order.size(); ++i) if (std::stoi(wantOrder[i]) != order[i]) ok = false;
        }
        if (!ok && ++failed <= 3) std::println(std::cerr, "bidi case failed: {}", line.substr(0, 160));
    }
    return {cases, failed};
}

}  // namespace

void runBidiTests() {
    {   // classes
        CHECK(bidiClass(U'a') == BidiClass::L && bidiClass(0x5D0) == BidiClass::R && bidiClass(0x627) == BidiClass::AL);
        CHECK(bidiClass(U'1') == BidiClass::EN && bidiClass(0x661) == BidiClass::AN && bidiClass(U' ') == BidiClass::WS);
        CHECK(bidiClass(U'(') == BidiClass::ON && bidiClass(0x202B) == BidiClass::RLE && bidiClass(0x2067) == BidiClass::RLI);
    }
    {   // plain left-to-right text needs nothing
        const std::u32string t = U"Hello, world 123";
        CHECK(!needsBidi(t));
        const BidiResult r = resolveBidi(t);
        CHECK(r.paragraphLevel == 0 && std::ranges::all_of(r.levels, [](std::uint8_t l) { return l == 0; }));
    }
    {   // Hebrew in an English sentence: the Hebrew word is level 1 and displayed reversed
        const std::u32string t = U"ab אבג cd";
        CHECK(needsBidi(t));
        const BidiResult r = resolveBidi(t);
        CHECK(r.paragraphLevel == 0 && r.levels[3] == 1 && r.levels[4] == 1 && r.levels[5] == 1 && r.levels[0] == 0 && r.levels[7] == 0);
        const auto order = visualOrder(r.levels);
        CHECK((order == std::vector<int>{0, 1, 2, 5, 4, 3, 6, 7, 8}));
    }
    {   // an Arabic paragraph takes direction RTL from its first strong letter, and the digits stay left to right inside it
        const std::u32string t = U"الع 123";
        const BidiResult r = resolveBidi(t);
        CHECK(r.paragraphLevel == 1 && r.levels[0] == 1 && r.levels[4] == 2);
        const auto order = visualOrder(r.levels);
        CHECK((order == std::vector<int>{4, 5, 6, 3, 2, 1, 0}));
    }
    {   // brackets mirror their direction with their content (N0)
        const std::u32string t = U"א(ב)ג";
        const BidiResult r = resolveBidi(t);
        CHECK(std::ranges::all_of(r.levels, [](std::uint8_t l) { return l == 1; }));
    }
    {   // the conformance file
        const std::string data = std::string(DARKSISTER_TEST_DATA_DIR) + "/BidiCharacterTest-sample.txt";
        auto [cases, failed] = runConformance(data);
        CHECK(cases > 1000);
        CHECK(failed == 0);
        if (const char* full = std::getenv("DARKSISTER_BIDI_FULL")) {
            auto [c2, f2] = runConformance(full);
            std::println("bidi: the full conformance file: {} cases, {} failed", c2, f2);
            CHECK(f2 == 0);
        }
    }
}
