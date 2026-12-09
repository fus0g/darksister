// SPDX-License-Identifier: MIT
// darksister.panels - what a bottom panel (build output, problems, a run log) or a side panel is made of: a header band with text
// tabs and buttons, a scrolling list of text lines with hover, text selection, per-row extras and a scrollbar, and the model of a
// selection that spans rows (with the text to copy). What the lines say and what a click does stays with the program.
export module darksister.panels;
import std;
import darksister.draw;
import darksister.font;
import darksister.geometry;
import darksister.widgets;

export namespace darksister::ui {

// ---------------------------------------------------------------- selection across rows

// A text selection over numbered rows: anchor and cursor are (row, byte column). `dragging` while the button is down; `moved`
// once the pointer travelled more than a few pixels (before that a release is a click on the row).
struct RowSel {
    bool active = false, dragging = false, moved = false;
    int tab = -1;                          // which view the selection belongs to
    int ar = 0, ac = 0, cr = 0, cc = 0;    // anchor / cursor
    float sx = 0, sy = 0;                  // where the press happened
    bool ordered() const { return ar < cr || (ar == cr && ac <= cc); }
    // Starts a selection at (row, col) from a press at (x, y).
    void begin(int tabId, int row, int col, float x, float y) { *this = {}; active = dragging = true; tab = tabId; ar = cr = row; ac = cc = col; sx = x; sy = y; }
    // Moves the cursor end; true once it counts as a drag.
    void extend(int row, int col, float x, float y, float scale) {
        cr = row; cc = col;
        if (std::hypot(x - sx, y - sy) > 3 * scale) moved = true;
    }
};
// The selected text, one line per row (the first and last row cut at the selection's columns).
std::string selectedRows(const RowSel& t, const std::function<std::string(int)>& rowText, int rows);

// ---------------------------------------------------------------- line view

struct LogLine {
    std::string text;
    Color color = Color::rgb(0xd1d4da);
    bool hoverable = false;               // highlighted under the pointer (a row that can be clicked)
};
struct LogStyle {
    Color hover = Color::rgb(0x1a1c21), selection = Color::rgb(0x3a4152), hint = Color::rgb(0x5c6070);
};

// A vertical list of text lines in the code font, in a body rectangle. The program owns the lines.
struct LogView {
    float scroll = 0;
    bool follow = false;                  // keep the last line in view

    static float maxScroll(int count, float lineH, float bodyH) { return std::max(0.0f, static_cast<float>(count) * lineH - bodyH); }
    // Applies `follow` and clamps the scroll position.
    void update(int count, float lineH, float bodyH) { scroll = std::clamp(follow ? maxScroll(count, lineH, bodyH) : scroll, 0.0f, maxScroll(count, lineH, bodyH)); }
    // The row and byte column under a point (clamped into the lines), for starting and extending a selection.
    std::pair<int, int> posAt(const Rect& body, float scale, float lineH, float cell, int count, const std::function<std::string(int)>& rowText, float x, float y) const;
    // `rowPre(i, y, text)` runs first for each visible row (a caret on a live line), `rowPost(i, y)` after the hover fill (a button).
    // `sel` is drawn when non-null; `hoverRow` is -1 for none. `hint` shows when there are no lines.
    void draw(Painter& p, const Rect& body, float lineH, float cell, int count, const std::function<LogLine(int)>& lineAt, int hoverRow, const RowSel* sel,
              std::string_view hint, const LogStyle& st, const std::function<void(int, float, const std::string&)>& rowPre = {},
              const std::function<void(int, float)>& rowPost = {}) const;
};

// ---------------------------------------------------------------- header band

struct HeaderTab {
    std::string text;
    Color idle, hot, active;              // text colour by state
    Color underline;                      // under the active tab
};
struct HeaderButton {
    std::string label;
    bool hoverFill = false;               // a rounded background under the pointer
    float gapBefore = 6;                  // unscaled px between this button and the one to its right (or the close box)
};
struct HeaderLayout {
    std::vector<Rect> tabs;
    std::vector<Rect> buttons;            // in the order given
    Rect close;
};
// Draws the header band at the top of a panel: text tabs on the left (the active one underlined), buttons and a close box on the
// right. `closeIcon(x, y, size, colour)` draws the close glyph. Returns where everything is, for hit tests.
HeaderLayout drawPanelHeader(Painter& p, const Rect& band, Color bg, const std::vector<HeaderTab>& tabs, int active, const std::vector<HeaderButton>& buttons,
                             Color buttonText, Color buttonTextHot, Color hoverBg, Color closeColor, const std::function<void(float, float, int, Color)>& closeIcon,
                             float mx, float my);

}  // namespace darksister::ui
