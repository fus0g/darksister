// SPDX-License-Identifier: MIT
// darksister.pdf - showing PDF files. PdfPages opens a document and renders its pages in the background with poppler's
// command line tools (pdfinfo, pdftoppm: no library to link, no PDF code in the program); PdfView lays the pages out in a scrolling
// column with zoom and draws them through a PictureCache. Rendering is asynchronous: a page that is not ready is drawn as a blank
// sheet and fills in when its picture arrives (poll() says when). Coordinates of the view are physical pixels.
export module darksister.pdf;
import std;
import darksister.draw;
import darksister.geometry;
import darksister.image;
import darksister.pictures;
import darksister.process;
import darksister.widgets;

export namespace darksister {

// Are pdfinfo and pdftoppm installed?
bool pdfToolsAvailable();

class PdfPages {
public:
    PdfPages() = default;
    PdfPages(const PdfPages&) = delete;
    PdfPages& operator=(const PdfPages&) = delete;
    ~PdfPages() { cancelAll(); }

    // Opens the file and reads the page sizes (pdfinfo, a few milliseconds). Keeps showing the old pictures until new ones arrive
    // when it is the same file again (a recompiled document).
    std::expected<void, std::string> open(const std::string& path);
    void close();
    bool isOpen() const { return !path_.empty(); }
    const std::string& path() const { return path_; }
    int count() const { return static_cast<int>(sizes_.size()); }
    std::pair<float, float> sizePt(int page) const { return sizes_.at(static_cast<std::size_t>(page)); }   // points (1/72 in)

    // The newest picture of a page and the width it was rendered at. If it is not the wanted width (`px`, quantised), a render of
    // the wanted one is started; nullptr while there is no picture at all.
    struct Shown { PictureCache::Key key = 0; int w = 0, h = 0; };
    std::optional<Shown> get(PictureCache& cache, int page, int px);
    // Collects finished renders into the cache. True when a page changed (redraw).
    bool poll(PictureCache& cache);
    // Something is being rendered: poll again soon.
    // (also while a size change is settling: the next render waits until the size has stopped moving, then `busy()` ends)
    bool busy() const { return !jobs_.empty() || !queue_.empty() || std::chrono::steady_clock::now() < settleUntil_ + std::chrono::milliseconds(80); }
    // Pages that nobody asked for since the last call are forgotten (their pictures are dropped) except `keep`.
    void trim(PictureCache& cache, const std::vector<int>& keep);

private:
    using Clock = std::chrono::steady_clock;
    struct Entry { PictureCache::Key key = 0; int px = 0; int w = 0, h = 0; bool stale = false; bool preview = false; int wantPx = 0; Clock::time_point wantSince{}; };
    struct Job {
        int page = 0, px = 0;
        bool preview = false;
        std::unique_ptr<Process> proc;
        std::string outRoot;
    };
    struct Want { int page, px; bool preview = false; };
    void request(int page, int px, bool preview);
    void startNext();
    void cancelAll();
    std::string path_;
    std::vector<std::pair<float, float>> sizes_;
    std::unordered_map<int, Entry> entries_;
    std::vector<Job> jobs_;
    std::deque<Want> queue_;
    std::uint64_t nextKey_ = 1, owner_ = 0;
    std::string tmpDir_;
    int generation_ = 0;
    Clock::time_point settleUntil_{};
};

// The scrolling column of pages.
struct PdfView {
    float scroll = 0, scrollX = 0;   // pixels
    float zoom = 1;                  // 1 = the page fills the width; 0.25 ... 5
    Rect area;                       // set by layout()

    struct PageBox { int page; Rect r; };   // on screen
    // Positions the pages in `area` (call after the area, zoom or document changed). `scale` is the UI scale.
    void layout(const PdfPages& doc, const Rect& r, float scale);
    float contentHeight() const { return contentH_; }
    float maxScroll() const { return std::max(0.0f, contentH_ - area.h); }
    float maxScrollX() const { return std::max(0.0f, contentW_ - area.w); }
    // Where the horizontal scrollbar runs (drawn while maxScrollX() > 0): along the bottom, clear of the vertical one.
    Rect trackX() const { return {area.x + 4 * scale_, area.bottom() - 9 * scale_, std::max(0.0f, area.w - 18 * scale_), 5 * scale_}; }
    void clamp() { scroll = std::clamp(scroll, 0.0f, maxScroll()); scrollX = std::clamp(scrollX, 0.0f, maxScrollX()); }
    // The pages that are (partly) visible.
    std::vector<PageBox> visible() const;
    // Draws the visible pages (a white sheet with a shadow, the rendered picture over it) and the scrollbar. `highlight` is a rectangle
    // in page points (page, x, y, w, h) to mark, e.g. the result of a SyncTeX search.
    struct Mark { int page = -1; float x = 0, y = 0, w = 0, h = 0; Color color; };
    void draw(ui::Painter& p, PdfPages& doc, PictureCache& cache, const Color& canvas, const std::vector<Mark>& marks = {});
    // The page and point (in points from the top-left corner of the page) under a screen position; page -1 outside the sheets.
    struct PagePoint { int page = -1; float x = 0, y = 0; };
    PagePoint pointAt(const PdfPages& doc, float px, float py) const;
    // Scrolls so that the point (page, y in points) is a third of the way down the view.
    void scrollToPoint(int page, float yPt);
    // The page in the middle of the view (0-based).
    int currentPage() const;
    void zoomBy(float factor, float anchorX, float anchorY);
    void wheel(float dy) { scroll = std::clamp(scroll + dy, 0.0f, maxScroll()); }
    void fit() { zoom = 1; scrollX = 0; }

private:
    struct Placed { Rect r; float wPt, hPt; };
    std::vector<Placed> placed_;   // in content coordinates (before scrolling)
    float contentH_ = 0, contentW_ = 0, scale_ = 1;
    float gap() const { return 14 * scale_; }
};


// The words of a PDF with their positions, for searching it. Reads the whole text once (`pdftotext -bbox`) and keeps it.
class PdfText {
public:
    struct Hit { int page = 0; float x = 0, y = 0, w = 0, h = 0; };   // points from the top-left of the page
    bool load(const std::string& path);   // false when pdftotext is missing or fails
    void clear() { words_.clear(); path_.clear(); }
    bool loaded() const { return !path_.empty(); }
    // Every place the text occurs (words joined by single spaces, so a phrase can span words). One Hit per word covered.
    // `group` receives, for each hit, the index of the match it belongs to.
    std::vector<Hit> search(std::string_view needle, bool matchCase, std::vector<int>* group = nullptr) const;
    int matchCount(std::string_view needle, bool matchCase) const;

    // ---- selecting. Words are numbered in reading order (column by column, not straight across the page); a selection is a
    // range of them (both ends included). `line` numbers the lines of the document, `para` marks the first word of a paragraph.
    struct Word { int page = 0; float x0 = 0, y0 = 0, x1 = 0, y1 = 0; std::string text; int line = 0; bool para = false; };
    int wordCount() const { return static_cast<int>(words_.size()); }
    const Word& word(int i) const { return words_.at(static_cast<std::size_t>(i)); }
    // The word under a point of a page (points from the top-left); with `nearest`, else the closest one on that page. -1: none.
    int wordAt(int page, float x, float y, bool nearest = false) const;
    // One rectangle per line covered by the range.
    std::vector<Hit> rangeRects(int a, int b) const;
    // The text of the range as running text: the lines of a paragraph are joined (words hyphenated at a line end are put back
    // together), paragraphs are separated by an empty line.
    std::string rangeText(int a, int b) const;
    // The first and last word of the line / paragraph that word `i` is in.
    std::pair<int, int> lineRange(int i) const;
    std::pair<int, int> paragraphRange(int i) const;
    // Parses the output of `pdftotext -bbox` (load() does this; public for tests).
    void parse(std::string_view bbox);
private:
    std::vector<Word> words_;
    std::string path_;
};

}  // namespace darksister
