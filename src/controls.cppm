// SPDX-License-Identifier: MIT
// darksister.controls - building blocks of bars, lists and popups that an IDE-like program is made of: outlined icon pills
// (activity bar, toolbar), a right-aligned status row, a scrolling selectable list, a popup list with icons, details and a
// footer (completion), and a prompt bar of labelled text fields (find, go to line). They draw and report where things are;
// what a row means and what a click does stays with the program.
export module darksister.controls;
import std;
import darksister.draw;
import darksister.font;
import darksister.icons;
import darksister.geometry;
import darksister.input;
import darksister.lineedit;
import darksister.widgets;

export namespace darksister::ui {

// ---------------------------------------------------------------- pills and icon buttons

struct PillStyle {
    Color edge = Color::rgb(0xffffff, 34), fill = Color::rgb(0x0d0e11);   // the outline and the dark inside
    Color hot = Color::rgb(0xffffff, 26);                                  // behind the icon under the pointer
};
// A pill (rounded to half its smaller side) with a light outline and a dark inside.
void pill(Painter& p, const Rect& r, const PillStyle& st = {});
// A glyph from the icon font centred in `r` (positions rounded to whole pixels).
void centeredGlyph(Painter& p, const Rect& r, int size, char32_t glyph, Color c);
// A small filled dot (badges, status lights) with its top-left at (x, y).
void dot(Painter& p, float x, float y, float d, Color c);

// ---------------------------------------------------------------- panel parts: pill tabs, chips, badges, icon buttons

// Text tabs in a band whose selected tab has a soft rounded background (a lighter one under the pointer). The band's y and h place the
// tabs 5 px (scaled) inside it. `pad` is the unscaled extra width of a tab. Returns each tab's rectangle.
std::vector<Rect> pillTabs(Painter& p, float x, float bandY, float bandH, const std::vector<std::string>& labels, int active, float pad, float mx, float my,
                           Color textOn, Color textOff);
// A small tinted pill with text (a branch name, a status): the background is `c` faded, the text `c` lightened. Advances x past it plus a gap.
void tintChip(Painter& p, float& x, float y, float h, std::string_view text, Color c);
// A count in a round-ended grey badge whose right edge is at xRight, centred in the row [rowY, rowY + rowH).
void countBadge(Painter& p, float xRight, float rowY, float rowH, std::string_view text, Color textColor);
// A small square icon button that lights up under the pointer (dismiss, replace). `iconColor` tints the glyph.
void iconAction(Painter& p, const Rect& b, char32_t glyph, bool hot, Color iconColor);
// A toolbar button with an icon and, unless `compact`, a label.
void toolButton(Painter& p, const Rect& r, char32_t icon, std::string_view label, bool compact, bool hot, Color text, Color textHot);

// ---------------------------------------------------------------- status row

// Segments laid out from the right edge leftwards, each separated by `gap`: text, lights and badges. `x` is the left edge so far.
struct StatusRow {
    Painter& p;
    Rect row;
    float x;       // the left edge of what has been placed
    float gap;
    StatusRow(Painter& painter, const Rect& r, float right, float gapPx) : p(painter), row(r), x(right), gap(gapPx) {}
    void text(std::string_view t, Color c) { x = p.labelRight(x, row.y, row.h, t, c) - gap; }
    // Text then no gap (the caller adds its own icon next to it).
    float textTight(std::string_view t, Color c) { x = p.labelRight(x, row.y, row.h, t, c); return x; }
    // A light of diameter d to the left, then `after` more space.
    void light(float d, Color c, float before, float after) { x -= d + before; dot(p, x, row.y + (row.h - d) / 2, d, c); x -= after; }
    void icon(char32_t glyph, int size, float before, Color c);   // an icon left of the text placed last, then the gap
};

// ---------------------------------------------------------------- list box

// A vertical list of equal rows that scrolls and has a selection. The program draws each row.
struct ListBox {
    float rowH = 34;
    float topPad = 0;        // space above the first row inside the area
    int sel = -1;
    float scroll = 0;
    int hover = -1;

    float maxScroll(int count, float viewH) const { return std::max(0.0f, static_cast<float>(count) * rowH - viewH); }
    void clamp(int count, float viewH) { scroll = std::clamp(scroll, 0.0f, maxScroll(count, viewH)); }
    void wheel(float dy, int count, float viewH) { scroll = std::clamp(scroll + dy, 0.0f, maxScroll(count, viewH)); }
    void scrollToSel(float viewH);                       // keep the selected row in view
    // The row at the point of a list whose area starts at areaTop (and x in [x0, x1]); -1 outside the rows.
    int rowAt(float areaTop, float y, int count) const;
    float rowY(float areaTop, int i) const { return areaTop + topPad + static_cast<float>(i) * rowH - scroll; }
    // Up / Down / Home / End / PageUp / PageDown move the selection; true when handled.
    bool key(const KeyEvent& k, int count, float viewH);
    // Calls fn(i, y, fullyVisible) for each row at least partly in [areaTop, areaTop + viewH).
    template <class Fn> void forRows(float areaTop, float viewH, int count, Fn&& fn) const {
        for (int i = 0; i < count; ++i) {
            const float y = rowY(areaTop, i);
            if (y + rowH < areaTop || y > areaTop + viewH) continue;
            fn(i, y, y >= areaTop && y + rowH <= areaTop + viewH);
        }
    }
};

// ---------------------------------------------------------------- popup list (completion)

struct PopupItem {
    char32_t glyph = 0;              // from the icon font; 0 for none
    Color glyphColor = Color::rgb(0xffffff);
    std::string label, detail;       // label in the code font; detail dimmed on the right
};
struct PopupStyle {
    Color text = Color::rgb(0xd1d4da), detail = Color::rgb(0x7a7e88), dim = Color::rgb(0x8a8e98), accent = Color::rgb(0xc0272d);
    Color border = Color::rgb(0x2e3036), scrollbar = Color::rgb(0x3a3d45);
};
struct PopupContent {
    std::vector<PopupItem> rows;     // the visible window of the list
    int total = 0, first = 0;        // how many items there are, and the index of rows[0]
    int sel = -1;                    // selected row within `rows`, or -1
    float cell = 8, lineH = 18;      // code font cell width and line height
    std::size_t maxDetail = 28;      // detail text is cut to this many characters
    std::string footLabel, footDetail;   // what the list had to cut, for the selected entry (empty: no footer)
    float maxWidth = 1000;
};
struct PopupMetrics { float w, h, rowH, listH, footH, iconW; };
PopupMetrics popupMetrics(Painter& p, const PopupContent& c);
// Draws the popup in `r` (sized with popupMetrics, placed by the program) as a glass panel.
void drawPopup(Painter& p, const Rect& r, const PopupContent& c, const PopupMetrics& m, const PopupStyle& st);
// The y of a popup of height h anchored to a text line: below it, or above when it would run past `bottom`.
float popupY(float lineTop, float lineH, float h, float bottom, float scale);

// ---------------------------------------------------------------- prompt bar

struct PromptField : LineEdit {
    std::string label;
};
struct PromptStyle {
    Color bg = Color::rgb(0x0b0c0f), border = Color::rgb(0x2e3036), text = Color::rgb(0xd1d4da), dim = Color::rgb(0x8a8e98);
    Color accent = Color::rgb(0xc0272d), caret = Color::rgb(0xe0454d);
};
// The rows of a bar at the bottom of a pane, one per field: "label:" then the field. `rightPad(i)` leaves room at the right of
// row i for something the program draws (a result count, a toggle); `trailing(i, row)` draws it. Returns each field's box.
std::vector<std::pair<Rect, int>> drawPromptBar(Painter& p, const Rect& bar, float rowH, const std::vector<PromptField>& fields, int active,
                                                bool caretOn, const PromptStyle& st, const std::function<float(int)>& rightPad,
                                                const std::function<void(int, const Rect&)>& trailing);

}  // namespace darksister::ui
