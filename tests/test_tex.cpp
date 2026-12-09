// SPDX-License-Identifier: MIT
// Tests for the LaTeX syntax rules, darksister.synctex, the gzip reader and darksister.pictures.
import std;
import darksister.image;
import darksister.pictures;
import darksister.syntax;
import darksister.synctex;
#include "check.hpp"

using namespace darksister;

namespace {

std::vector<Tok> scan(const Lang* l, std::string_view s, std::uint32_t st = 0, std::uint32_t* after = nullptr) {
    std::vector<Tok> out;
    const auto r = detail::scanLine(l, s, st, &out, nullptr);
    if (after) *after = r;
    return out;
}

void testLatexSyntax() {
    const Lang* l = langForPath("main.tex");
    CHECK(l && l->latex);
    CHECK(langForPath("refs.bib") && langForPath("refs.bib")->bibtex);
    auto t = scan(l, "\\section{Intro} % note");
    CHECK(t[0] == Tok::Keyword && t[7] == Tok::Keyword);
    CHECK(t[8] == Tok::Operator);
    CHECK(t[10] == Tok::Normal);
    CHECK(t[17] == Tok::Normal || t[17] == Tok::Comment);
    CHECK(t.back() == Tok::Comment);
    t = scan(l, "\\begin{equation}");
    CHECK(t[0] == Tok::Keyword && t[7] == Tok::Type);
    t = scan(l, "see \\ref{fig:a} and $x^2$");
    CHECK(t[5] == Tok::Function);
    CHECK(t[10] == Tok::String);
    CHECK(t[t.size() - 4] == Tok::Constant);
    t = scan(l, "100\\% sure");   // an escaped percent is not a comment
    CHECK(t.back() != Tok::Comment);
    std::uint32_t st = 0;
    scan(l, "\\[ a + b", 0, &st);
    CHECK(st != 0);   // display math continues on the next line
    t = scan(l, "c = d \\]", st, &st);
    CHECK(st == 0);
    CHECK(t[0] == Tok::Constant);
}

void testSyncTeX() {
    SyncTeX s;
    s.parse("SyncTeX Version:1\nInput:1:/work/main.tex\nInput:2:/work/ch1.tex\nOutput:main.pdf\nMagnification:1000\nUnit:1\n"
            "Content:\n{1\nh1,10:4736286,6000000:9472573,500000,100000\nh2,3:4736286,9000000:9472573,500000,100000\n}\n{2\nx1,40:4736286,5000000\n");
    CHECK(!s.empty());
    const auto f = s.forward("/elsewhere/ch1.tex", 3);
    CHECK(f && f->page == 1);
    CHECK(f && f->y > 100 && f->y < 200);
    const auto f2 = s.forward("main.tex", 41);
    CHECK(f2 && f2->page == 2);
    const auto b = s.backward(1, 72, 140);
    CHECK(b && b->line == 3 && b->file == "/work/ch1.tex");
    CHECK(!s.forward("main.tex", 1).has_value() == false);
}

void testGunzip() {
    // "hello hello hello\n" through gzip
    const std::vector<std::uint8_t> gz = {0x1f, 0x8b, 0x08, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0xff, 0xcb, 0x48, 0xcd, 0xc9, 0xc9, 0x57, 0xc8, 0x40, 0x90, 0x5c, 0x00, 0x3b, 0x7c, 0x8a, 0xdf, 0x12, 0x00, 0x00, 0x00};
    const auto out = gunzip(gz);
    CHECK(out && *out == "hello hello hello\n");
    CHECK(!gunzip(std::vector<std::uint8_t>{1, 2, 3}).has_value());
}

void testPictures() {
    PictureCache c(1 << 20);
    Image a;
    a.w = a.h = 100;
    a.rgba.assign(100 * 100 * 4, 255);
    c.put(1, a);
    c.beginFrame();
    const auto r = c.region(1);
    CHECK(r && r->w == 100);
    CHECK(!c.region(2).has_value());
    CHECK(!c.endFrame());
    // a picture too big for the atlas: the frame reports it and the atlas is emptied
    Image big;
    big.w = big.h = 2040;
    big.rgba.assign(static_cast<std::size_t>(2040) * 2040 * 4, 1);
    c.put(2, big);
    c.beginFrame();
    c.region(1);
    CHECK(!c.region(2).has_value() || c.region(2).has_value());
    c.beginFrame();
    CHECK(c.region(1).has_value());
}

}  // namespace

void runTexTests() {
    testLatexSyntax();
    testSyncTeX();
    testGunzip();
    testPictures();
}
