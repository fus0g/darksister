// SPDX-License-Identifier: MIT
// Tests for darksister.util: UTF-8, file reading, the PNG writer and the log sink.
import std;
import darksister.util;
#include "check.hpp"

using namespace darksister;

void runUtilTests() {
    namespace fs = std::filesystem;
    {   // UTF-8
        std::string s = "a\xC3\xA9\xE2\x82\xAC\xF0\x9F\x98\x80";   // a, e-acute, euro sign, an emoji
        std::size_t i = 0;
        CHECK(decodeUtf8(s, i) == U'a' && i == 1);
        CHECK(decodeUtf8(s, i) == 0xE9 && i == 3);
        CHECK(decodeUtf8(s, i) == 0x20AC && i == 6);
        CHECK(decodeUtf8(s, i) == 0x1F600 && i == 10);
        CHECK(utf8Length(s) == 4);
        CHECK(utf8Next(s, 1) == 3 && utf8Prev(s, 3) == 1 && utf8Prev(s, 0) == 0 && utf8Next(s, s.size()) == s.size());
        std::string bad = "\xC3\x28";                               // an invalid sequence consumes one byte and yields U+FFFD
        i = 0;
        CHECK(decodeUtf8(bad, i) == kReplacementChar && i == 1);
        std::string out;
        for (char32_t c : {U'a', char32_t{0xE9}, char32_t{0x20AC}, char32_t{0x1F600}}) appendUtf8(out, c);
        CHECK(out == s);                                            // encode and decode agree
    }
    {   // files and PNG
        const fs::path dir = fs::temp_directory_path() / "darksister-util-test";
        fs::remove_all(dir);
        fs::create_directories(dir);
        { std::ofstream(dir / "a.txt") << "hello"; }
        CHECK(readFile(dir / "a.txt").value_or("") == "hello");
        CHECK(!readFile(dir / "missing.txt") && !readFile(dir));
        std::vector<std::uint8_t> px(4 * 3 * 4, 200);               // a 4x3 image
        CHECK(writePng(dir / "t.png", 4, 3, px));
        const auto png = readFile(dir / "t.png").value_or("");
        CHECK(png.size() > 40 && png.substr(1, 3) == "PNG");
        CHECK(!writePng(dir / "short.png", 4, 3, std::span<const std::uint8_t>(px).first(8)));   // too few pixels
        const std::string abc = "123456789";
        CHECK(crc32(0, reinterpret_cast<const std::uint8_t*>(abc.data()), abc.size()) == 0xCBF43926u);   // the standard check value
        fs::remove_all(dir);
    }
    {   // log sink
        std::vector<std::string> seen;
        setLogSink([&](std::string_view m) { seen.emplace_back(m); });
        logMessage("one");
        logMessage("two");
        CHECK(seen == (std::vector<std::string>{"one", "two"}));
        setLogSink({});
    }
}
