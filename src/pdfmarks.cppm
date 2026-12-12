// SPDX-License-Identifier: MIT
// darksister.pdfmarks - markings on a PDF (highlight, underline, strike-through, box, note), kept in a file of their own so they
// survive the document being generated again: a text marking remembers its words and finds them after the text has moved.
export module darksister.pdfmarks;
import std;
import darksister.pdf;

export namespace darksister {

struct PdfMark {
    enum class Kind { Highlight, Underline, Strike, Box, Note };
    Kind kind = Kind::Highlight;
    int id = 0;
    int page = 0;                    // of the first rectangle
    std::uint32_t color = 0xffd54a;  // RGB
    std::vector<PdfText::Hit> rects; // points from the top-left of their page
    std::string quote;               // the words it covers (Note: the word it sits by)
    std::string before, after;       // a few words around them, to tell repeats apart
    std::string note;
    bool orphan = false;             // the words are no longer in the document (kept, not shown)
    float dx = 0, dy = 0;            // Note: offset from its word
};

class PdfMarks {
public:
    const std::vector<PdfMark>& all() const { return marks_; }
    bool empty() const { return marks_.empty(); }
    PdfMark* find(int id);
    // Adds a marking over the words a..b of `text`.
    int addRange(PdfMark::Kind kind, std::uint32_t color, const PdfText& text, int a, int b);
    int addBox(std::uint32_t color, int page, float x, float y, float w, float h);
    int addNote(std::uint32_t color, const PdfText& text, int page, float x, float y, std::string note);
    void setNote(int id, std::string note);
    void setColor(int id, std::uint32_t color);
    void remove(int id);
    void removeAll();
    bool undo();
    // The topmost visible marking at a point, 0 when none. Notes are a square of 14 points.
    int hit(int page, float x, float y) const;
    // Puts the markings back on their words after the document changed. True when anything moved.
    bool reanchor(const PdfText& text);

    bool load(const std::string& file);        // a missing file is an empty set
    bool save(const std::string& file) const;  // an empty set removes the file
    void clear() { marks_.clear(); history_.clear(); next_ = 1; }

private:
    void remember();
    std::vector<PdfMark> marks_;
    std::vector<std::vector<PdfMark>> history_;
    int next_ = 1;
};

}  // namespace darksister
