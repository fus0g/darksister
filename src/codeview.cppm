// SPDX-License-Identifier: MIT
// darksister.codeview — draws a TextDocument as a code editor: line highlight, selection, bracket match, indent guides,
// syntax-coloured text on a fixed character grid, the caret and the line-number gutter. Everything an IDE adds on top (find
// matches, diagnostics, inline hints, blame, version-control marks) goes in through hooks, so the view knows nothing about it.
export module darksister.codeview;
import std;
import darksister.draw;
import darksister.geometry;
import darksister.input;
import darksister.syntax;
import darksister.textbuffer;
import darksister.textdocument;
import darksister.widgets;

export namespace darksister::ui {

struct CodeStyle {
    Color bg = Color::rgb(0x0a0b0d), lineHl = Color::rgb(0x15171b);
    Color selection = Color::rgb(0x4d171c), selectionIdle = Color::rgb(0x34363d);   // the editor has / has not the keyboard
    Color bracket = Color::rgb(0x7d8494), guide = Color::rgb(0x1f2126), caret = Color::rgb(0xe0454d);
    Color lineNum = Color::rgb(0x565962), lineNumActive = Color::rgb(0xaeb2bb);
    std::array<Color, 11> syntax = {   // indexed by Tok
        Color::rgb(0xd1d4da), Color::rgb(0xcf8e6d), Color::rgb(0x4ec9b0), Color::rgb(0x6aab73), Color::rgb(0xb5cea8), Color::rgb(0x6c7280),
        Color::rgb(0xc586c0), Color::rgb(0x56a8f5), Color::rgb(0xd1d4da), Color::rgb(0xc77dbb), Color::rgb(0x7fb7ff)};
};

// Text inserted between characters of a line (type hints, parameter names): it takes `width` pixels at byte column `col`.
struct CodeInlay {
    int col = 0;
    float width = 0;
    std::function<void(float x, float y)> draw;
};

struct CodeView {
    Rect area;                    // the whole editor, gutter included
    float gutterW = 0;            // the line numbers take the left `gutterW` pixels
    float textX = 0;              // where column 0 is with no horizontal scroll
    float cell = 8, lineH = 18;   // the character grid
    bool active = true;           // the editor has the keyboard: the selection is drawn in the strong colour
    struct Caret { float xl = 0, xr = 0, yt = 0, yb = 0; };
    std::optional<Caret> caret;   // in document coordinates (before scrolling); drawn as a bar with rounded ends

    // Hooks. Rows are `ln`; y is the top of the row on screen. Document x of a byte column is baseX + colX(ln, col).
    std::function<float(int ln, int byteCol)> colX;                    // default: the display column times `cell`
    std::function<void(int ln, float y)> lineBackground;               // under the selection, over the current-line highlight
    std::function<const std::vector<CodeInlay>*(int ln)> inlays;
    std::function<Color(int ln, Tok tok)> textColor;                   // default: the style's syntax colour
    std::function<void(int first, int last, float baseX)> afterText;   // squiggles, anything drawn over the text
    std::function<void(int first, int last, float baseX)> afterCaret;  // e.g. inline blame
    std::function<void(int ln, float y)> gutterLine;                   // marks next to the line number
    std::function<void(int first, int last)> afterGutter;

    void draw(Painter& p, TextDocument& d, const CodeStyle& style) const;
    float baseX(const TextDocument& d) const { return textX - std::round(d.scrollX); }
};

// A scaled-down picture of the whole document beside the editor: one bar per run of same-coloured text, a slider for the
// viewport, click and drag to jump.
class Minimap {
public:
    struct Run { std::uint16_t c0, c1; std::uint8_t tok; };
    struct Metrics { float rowH, offset, content; };

    // True when the picture no longer matches the document (edited, or another tab width).
    bool stale(const TextDocument& d) const { return doc_ != &d || version_ != d.buf.version() || tab_ != d.tabWidth; }
    void rebuild(TextDocument& d);   // highlights the first 20000 lines
    Metrics metrics(const TextDocument& d, const Rect& mm, float scale, float maxScroll) const;
    // The scroll position that puts the document row under screen y in the middle of the editor (clamp to [0, maxScroll]).
    float jumpTarget(const TextDocument& d, const Rect& mm, float scale, float maxScroll, float lineH, float viewH, float y) const;
    // Pointer over the picture (not over the scrollbar strip on its right).
    static bool hit(const Rect& mm, float scale, float x, float y) { return mm.w > 0 && mm.contains(x, y) && x < mm.right() - 12 * scale; }
    // Rebuilds when stale and draws; `dragging` lights the slider.
    void draw(Painter& p, TextDocument& d, const Rect& mm, float lineH, float viewH, float maxScroll, bool dragging, const CodeStyle& st);

private:
    const TextDocument* doc_ = nullptr;
    std::uint64_t version_ = 0;
    int tab_ = 0;
    std::vector<std::vector<Run>> lines_;
};

// The animated caret: the bar stretches towards its target and settles in about 90 ms, so it glides between positions.
// Feed it the target each frame; hand caret() to CodeView::caret.
struct CaretAnimator {
    float xl = 0, xr = 0, yt = 0, yb = 0;
    bool init = false;
    const TextDocument* doc = nullptr;
    float cell = 0, line = 0;
    // x is the text-relative x of the cursor (including any inlays before it). Returns true while the caret is still moving.
    // `snap` jumps at once (first frame, another document, a changed font size, screenshots).
    bool step(const TextDocument& d, float x, float cellW, float lineH, float scale, float textW, float editorH, float dt, bool snap);
    std::optional<CodeView::Caret> caret(const TextDocument& d) const { return init && doc == &d ? std::optional(CodeView::Caret{xl, xr, yt, yb}) : std::nullopt; }
    static bool chase(float& lo, float& hi, float tlo, float thi, float dt, float snapDist);
};

// Counts clicks for selection: a second press near the first within 450 ms is a double click, then a triple, then back to one.
class ClickCounter {
public:
    int press(float x, float y, float scale);
    int count() const { return count_; }
private:
    int count_ = 0;
    float x_ = 0, y_ = 0;
    std::chrono::steady_clock::time_point time_{};
};

// The text position under a pointer in an editor drawn by CodeView (area = the editor rectangle including the gutter).
// `dcolAt(line, x)` turns a text-relative x into a display column (inlays shift columns); default: x / cell.
Pos posAtPoint(const TextDocument& d, const Rect& area, float textX, float lineH, float cell, float mx, float my,
               const std::function<int(int, float)>& dcolAt = {});
// A press in the text: counts the click, then places the cursor (shift extends), selects the word or the line. True when a
// drag selection starts (a single click).
bool pressInText(TextDocument& d, Pos at, bool shift, ClickCounter& clicks, float mx, float my, float scale);
// While the button is held: extends the selection to the pointer and scrolls when it is above or below the area.
void dragSelect(TextDocument& d, const Rect& area, float lineH, Pos at, float my);

// The standard editor key bindings on a document: arrows, Home / End, PageUp / PageDown (`pageRows` rows), Backspace, Delete, Enter
// (Ctrl: new line below, Ctrl+Shift: above), Tab / Shift+Tab, Escape (drop the selection), typed text, undo / redo (Ctrl+Z, Ctrl+Shift+Z,
// Ctrl+Y), select all, copy / cut / paste (nothing selected: the whole line), Ctrl+L, Ctrl+/ (comment), Ctrl+D (duplicate lines),
// Ctrl+J (join), Ctrl+K (delete lines), Ctrl+] and Ctrl+[ (indent), Alt+Up / Down (move lines). Returns true when the key was used;
// shortcuts that are the program's own (save, open, tabs) return false.
struct EditorClipboard {
    std::function<std::string()> get;
    std::function<void(const std::string&)> set;
};
bool editorKey(TextDocument& d, const KeyEvent& k, int pageRows, const EditorClipboard& clip);
// Scrolls (document.targetY / scrollX) so the cursor is inside the editor: `viewH` and `textW` are the text area's size.
void revealCursor(TextDocument& d, float viewH, float textW, float lineH, float cell);

// Scrollbar mouse handling of a scrolling view whose bar sits in the right 14 px (scaled) of `area`.
inline bool inScrollbar(const Rect& area, float scale, float maxScroll, float x, float y) { return area.contains(x, y) && x >= area.right() - 14 * scale && maxScroll > 0; }
// While dragging the bar: the scroll position for the pointer at y (the track is the area's height).
inline float scrollbarDragTarget(const Rect& area, float maxScroll, float y) { return std::clamp((y - area.y) / std::max(1.0f, area.h), 0.0f, 1.0f) * maxScroll; }

}  // namespace darksister::ui
