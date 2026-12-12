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

// Two columns under a heading that spans both, as `pdftotext -bbox` gives them: row by row, straight across the page.
std::string twoColumns() {
    std::string x = "<page width=\"600\" height=\"800\">";
    auto word = [&](float x0, float x1, float y, std::string_view t) { x += std::format("<word xMin=\"{}\" yMin=\"{}\" xMax=\"{}\" yMax=\"{}\">{}</word>", x0, y, x1, y + 9, t); };
    auto row = [&](float left, float right, float y, const std::string& text) {   // the words of one line, justified to the column
        std::istringstream in{text};
        std::vector<std::string> w;
        for (std::string s; in >> s;) w.push_back(s);
        const float each = (right - left - 4 * (w.size() - 1)) / w.size();
        for (std::size_t i = 0; i < w.size(); ++i) word(left + i * (each + 4), left + i * (each + 4) + each, y, w[i]);
    };
    row(150, 450, 40, "A Heading Over Both Columns");
    const std::array<std::string, 6> l{"Laptops contain a discrete (D-", "GPU) and a game nor-", "mally uses e\uFB03cient only one", "of them for each frame", "that it draws on screen", "for the player."};
    const std::array<std::string, 6> r{"What is the cost of", "moving the work to the", "other processor when a", "game is running and how", "does the image quality change", "with each of them?"};
    for (int i = 0; i < 6; ++i) {
        const float y = 70 + 10 * static_cast<float>(i);
        row(i == 0 ? 60 : 50, i == 5 ? 160 : 300, y, l[static_cast<std::size_t>(i)]);
        row(312, i == 5 ? 420 : 562, y, r[static_cast<std::size_t>(i)]);
    }
    row(60, 300, 130, "A second paragraph starts here");
    return x + "</page>";
}

void runPdfLayoutTests() {
    PdfText t;
    t.parse(twoColumns());
    auto find = [&](std::string_view w) { for (int i = 0; i < t.wordCount(); ++i) if (t.word(i).text == w) return i; return -1; };
    CHECK(find("Heading") == 1);
    CHECK(find("Laptops") == 5);
    CHECK(find("second") < find("What"));   // the whole left column, then the right one
    const auto [a, b] = t.paragraphRange(find("game"));
    CHECK(t.rangeText(a, b) == "Laptops contain a discrete (D-GPU) and a game normally uses efficient only one of them for each frame that it draws on screen for the player.");
    const auto [c, d] = t.lineRange(find("discrete"));
    CHECK(t.rangeText(c, d) == "Laptops contain a discrete (D-");
    CHECK(t.rangeText(find("player."), find("second")) == "player.\n\nA second");
    CHECK(t.rangeRects(c, d).size() == 1 && t.rangeRects(c, d).front().w < 260);   // never across the gutter
}

void runPdfMarksTests() {
    runPdfLayoutTests();
    PdfText caps;   // "INTRODUCTION" in small capitals arrives as two touching words
    caps.parse("<page width=\"600\" height=\"800\"><word xMin=\"50\" yMin=\"10\" xMax=\"54\" yMax=\"20\">I.</word><word xMin=\"60\" yMin=\"10\" xMax=\"64\" yMax=\"20\">I</word><word xMin=\"64.1\" yMin=\"11.5\" xMax=\"110\" yMax=\"19.5\">NTRODUCTION</word></page>");
    CHECK(caps.rangeText(0, 2) == "I. INTRODUCTION");
    PdfText t;
    t.parse(page({"the quick brown fox", "jumps over the dog"}));
    CHECK(t.wordCount() == 8);
    CHECK(t.wordAt(0, 100, 105) == 1);
    CHECK(t.wordAt(0, 500, 105) == -1);
    CHECK(t.wordAt(0, 500, 105, true) == 3);
    CHECK(t.rangeText(2, 5) == "brown fox jumps over");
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
