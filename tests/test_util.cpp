// SPDX-License-Identifier: MIT
// Tests for darksister.util: UTF-8, display columns, file reading and atomic saving, the PNG writer and the log sink.
#include <sys/stat.h>
import std;
import darksister.util;
#include "check.hpp"

using namespace darksister;

static void testColumns() {
    CHECK(displayCol("a\tb", 2, 4) == 4 && displayCol("\xC3\xA9x", 3, 4) == 2);   // a tab goes to the next stop; UTF-8 is one cell
    CHECK(byteColAt("a\tb", 4, 4) == 2 && byteColAt("a\tb", 1, 4) == 1 && byteColAt("ab", 9, 4) == 2);
}

static void testAtomicSave() {
    namespace fs = std::filesystem;
    const fs::path dir = fs::temp_directory_path() / "darksister-atomic-save-test";
    fs::remove_all(dir);
    fs::create_directories(dir);
    CHECK(writeFileAtomic(dir / "new.txt", "one"));
    CHECK(readFile(dir / "new.txt").value_or("") == "one");
    ::chmod((dir / "new.txt").c_str(), 0640);
    CHECK(writeFileAtomic(dir / "new.txt", std::string(100000, 'x')));
    CHECK(readFile(dir / "new.txt")->size() == 100000);
    struct stat st{};
    CHECK(::stat((dir / "new.txt").c_str(), &st) == 0 && (st.st_mode & 07777) == 0640);   // permissions kept
    fs::create_symlink("new.txt", dir / "link.txt");
    CHECK(writeFileAtomic(dir / "link.txt", "via link"));
    CHECK(fs::is_symlink(dir / "link.txt") && readFile(dir / "new.txt").value_or("") == "via link");   // the link survives
    int stray = 0;
    for (const auto& e : fs::directory_iterator(dir)) stray += e.path().filename().string().starts_with(".save-");
    CHECK(stray == 0);                                                                       // no temporary file left behind
    CHECK(!writeFileAtomic(dir / "missing" / "x.txt", "no folder"));
    fs::remove_all(dir);
}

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
    testColumns();
    testAtomicSave();
}
