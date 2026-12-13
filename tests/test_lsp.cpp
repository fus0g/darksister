// SPDX-License-Identifier: MIT
// Tests for darksister.json and the helpers of darksister.lsp.
import std;
import darksister.json;
import darksister.lsp;
#include "check.hpp"

using namespace darksister;

void runLspTests() {
    const auto v = json::parse(R"({"a":[1,2.5,true,null],"s":"x\né 😀"})");
    CHECK(v.has_value());
    CHECK((*v)["a"].size() == 4);
    CHECK((*v)["a"][std::size_t{1}].num() == 2.5);
    CHECK((*v)["s"].str() == "x\n\xC3\xA9 \xF0\x9F\x98\x80");
    CHECK((*v)["missing"]["deeper"].isNull());
    CHECK(json::parse(json::dump(*v)).has_value());
    CHECK(!json::parse("{\"a\":").has_value());

    const std::string line = "a\xC3\xA9\xF0\x9F\x98\x80z";   // 1, 2 and 4 bytes; 1, 1 and 2 UTF-16 units
    CHECK(lsp::utf16Column(line, 7) == 4);
    CHECK(lsp::byteColumn(line, 4) == 7);
    CHECK(lsp::byteColumn(line, 99) == static_cast<int>(line.size()));
    CHECK(lsp::uriToPath(lsp::pathToUri("/tmp/a b/é.tex")) == "/tmp/a b/é.tex");
}
