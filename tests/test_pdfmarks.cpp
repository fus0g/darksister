import std;
import darksister.pdf;
import darksister.pdfmarks;

#include "check.hpp"

using namespace darksister;

namespace {
std::string page(std::initializer_list<std::string_view> lines) {
    std::string x = "<page width=\"600\" height=\"800\">";
    float y = 100;
    for (const auto line : lines) {
        std::istringstream in{std::string(line)};
        float px = 50;
        for (std::string w; in >> w;) { x += std::format("<word xMin=\"{}\" yMin=\"{}\" xMax=\"{}\" yMax=\"{}\">{}</word>", px, y, px + 40, y + 10, w); px += 45; }
        y += 14;
    }
    return x + "</page>";
}
}  // namespace

void runPdfMarksTests() {
    PdfText t;
    t.parse(page({"the quick brown fox", "jumps over the dog"}));
    CHECK(t.wordCount() == 8);
    CHECK(t.wordAt(0, 100, 105) == 1);
    CHECK(t.wordAt(0, 500, 105) == -1);
    CHECK(t.wordAt(0, 500, 105, true) == 3);
    CHECK(t.rangeText(2, 5) == "brown fox\njumps over");
    CHECK(t.rangeRects(5, 2).size() == 2);

    PdfMarks m;
    const int id = m.addRange(PdfMark::Kind::Highlight, 0x123456, t, 6, 7);   // "the dog"
    m.addNote(0xff0000, t, 0, 60, 104, "two\nlines \\ here");
    const auto file = (std::filesystem::temp_directory_path() / std::format("ds-marks-{}", std::chrono::steady_clock::now().time_since_epoch().count())).string();
    CHECK(m.save(file));
    PdfMarks r;
    CHECK(r.load(file));
    CHECK(r.all().size() == 2);
    CHECK(r.all()[0].color == 0x123456);
    CHECK(r.all()[0].quote == "the dog");
    CHECK(r.all()[1].note == "two\nlines \\ here");

    PdfText moved;   // a line inserted above: the marking follows its words, and the repeat with other neighbours is not taken
    moved.parse(page({"a new first line", "the dog sleeps", "the quick brown fox", "jumps over the dog"}));
    CHECK(r.reanchor(moved));
    CHECK(r.all()[0].rects.front().y == 142);
    CHECK(r.hit(0, r.all()[0].rects.front().x + 1, 143) == r.all()[0].id);

    PdfText gone;
    gone.parse(page({"nothing in common"}));
    r.reanchor(gone);
    CHECK(r.all()[0].orphan);

    m.remove(id);
    CHECK(m.all().size() == 1);
    CHECK(m.undo());
    CHECK(m.all().size() == 2);
    m.removeAll();
    CHECK(m.save(file));
    CHECK(!std::filesystem::exists(file));
}
