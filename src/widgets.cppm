// SPDX-License-Identifier: MIT
// darksister.widgets — reusable pieces of interface drawn into a DrawList: labels, a glass panel, scrollbars, a popup menu,
// tooltips, text-field helpers and a terminal view. Widgets keep their own state and take their colours from a `Theme`;
// the program decides where they go (by hand or with darksister.layout) and forwards pointer and key events to them.
export module darksister.widgets;
import std;
import darksister.draw;
import darksister.font;
import darksister.icons;
import darksister.geometry;
import darksister.input;
import darksister.lineedit;
import darksister.terminal;

export namespace darksister::ui {

// Colours used by the widgets. The defaults are a dark theme with a crimson accent.
struct Theme {
    Color text = Color::rgb(0xd1d4da), dim = Color::rgb(0x8a8e98), border = Color::rgb(0x2e3036);
    Color selection = Color::rgb(0x4d171c);           // the highlighted menu item
    Color accent = Color::rgb(0xb01e23);              // text-field selection (drawn translucent), the active row of a tree
    Color rowIdle = Color::rgb(0x1a1c21), rowHover = Color::rgb(0x121317), guide = Color::rgb(0x1f2126);   // tree rows and indent guides
    Color scrollbar = Color::rgb(0x7a8090, 110);
    Color disabled = Color::rgb(0x5d606a), hint = Color::rgb(0x7a7e88), danger = Color::rgb(0xe8a09f);
    Color panelEdge = Color::rgb(0xffffff, 38), panelFill = Color::rgb(0x0b0c0f, 205);   // glass panel: rim and blurred body
};

// Where and how to draw: the draw list, the font, the UI scale factor and the colours.
struct Painter {
    DrawList& dl;
    FontAtlas& font;
    float scale = 1;
    const Theme& theme;

    void fill(float x, float y, float w, float h, Color c, float radius = 0) { dl.rect(font, x, y, w, h, c, radius); }
    void fill(const Rect& r, Color c, float radius = 0) { dl.rect(font, r.x, r.y, r.w, r.h, c, radius); }
    float lineHeight() { return font.uiLineHeight(); }
    float width(std::string_view t) { return font.uiWidth(t); }

    // UI text vertically centred in the row [rowY, rowY + rowH), clipped at maxX; returns the end x.
    float label(float x, float rowY, float rowH, std::string_view t, Color c, float maxX = std::numeric_limits<float>::infinity()) {
        return dl.uiText(font, x, std::round(rowY + (rowH - font.uiLineHeight()) / 2), t, c, maxX);
    }
    // Text that ends at xRight; returns its left x.
    float labelRight(float xRight, float rowY, float rowH, std::string_view t, Color c);
    // Text centred on cx; returns its width.
    float labelCenter(float cx, float rowY, float rowH, std::string_view t, Color c);

    // A floating panel (menus, tooltips, popups): a soft shadow, a light rim and a translucent body that the renderer blurs.
    void glassPanel(const Rect& r, float radius);

    // `t` cut to fit in maxW with an ellipsis ("" when even that does not fit).
    std::string fit(std::string_view t, float maxW);
    // `t` broken at spaces into lines no wider than maxW (a single word wider than that stays on its own line).
    std::vector<std::string> wrap(std::string_view t, float maxW);

    // A scrollbar thumb from scrollThumb().
    void scrollbar(const Rect& thumb) { fill(thumb, theme.scrollbar, thumb.w / 2); }
};

// The thumb of a vertical scrollbar at x (width w) on the track [trackY, trackY + trackH). `extent` is the height the thumb
// stands for (the content height, plus any room scrolled past the end); `scroll` / `maxScroll` place it. At least minH tall.
Rect scrollThumb(float x, float w, float trackY, float trackH, float extent, float scroll, float maxScroll, float minH);
// The same for a horizontal scrollbar at y (height h) on the track [trackX, trackX + trackW).
Rect scrollThumbH(float y, float h, float trackX, float trackW, float extent, float scroll, float maxScroll, float minW);

// ---------------------------------------------------------------- card grid

// Equal cards (a picture and a caption) filling an area row by row: a gallery to choose from. The grid scrolls by whole rows, so
// no card is ever cut off and nothing needs clipping. The program draws the cards and keeps the selection and the first row.
struct CardGrid {
    Rect area;
    int cols = 1, rows = 1;                  // across, and how many rows fit
    float cardW = 0, cardH = 0, gap = 0;

    // Cards at least `minW` wide, `aspect` times as high as wide plus `extra` (the caption).
    static CardGrid fit(const Rect& area, float minW, float aspect, float extra, float gap);
    // Where card `i` goes when the grid starts at row `first`; an empty rectangle when it is not visible.
    Rect cell(int i, int first) const;
    int maxFirst(int count) const;
    // The first row that shows card `i`, changing `first` as little as possible.
    int reveal(int i, int first) const;
    // The card selected after Left, Right, Up, Down, Home, End, PageUp or PageDown; `sel` for any other key.
    int move(int sel, int count, Key key) const;
};

// ---------------------------------------------------------------- popup menu

struct MenuItem {
    std::string label, hint;      // hint: a shortcut, drawn on the right
    int id = 0;                   // the program's own number for the entry
    bool enabled = true;
    bool separator = false;
    bool danger = false;          // destructive: drawn in the danger colour
};

// A context menu or dropdown. Fill `items`, call place(), forward pointer moves (itemAt) and keys (key), call draw().
struct Menu {
    bool open = false;
    Rect rect;
    std::vector<MenuItem> items;
    int hover = -1;
    float itemH = 0, sepH = 0;

    // Sizes the menu for its items and puts its corner at (x, y), kept 4 px (scaled) inside the area [0, W) x [0, H).
    void place(Painter& p, float x, float y, float W, float H);
    // The enabled-or-not item under the point, -1 for none or a separator.
    int itemAt(float px, float py, float scale) const;
    enum class KeyResult { None, Activate, Close };
    // Up / Down move the highlight over enabled items; Enter asks to run `hover`, Escape to close.
    KeyResult key(const KeyEvent& k);
    void draw(Painter& p) const;
};

// ---------------------------------------------------------------- tree view

// What the tree view needs to know about one visible row.
struct TreeRow {
    int depth = 0;
    bool branch = false, expanded = false;   // a folder, and whether it is open
    bool selected = false;
    bool active = false;                     // e.g. the file open in the editor
    bool hover = false;
    bool drop = false;                       // the target of a drag in progress
};

// A scrolling list of rows with indentation: file trees, outlines, any hierarchy. The view draws the row backgrounds, indent
// guides, expand arrows and the scrollbar, and calls `content` for what the row says (icon, name, badges). The program owns
// the data, the scroll offset and the selection.
struct TreeView {
    float rowH = 26;
    int chevronSize = 9;
    bool focused = false;                    // the selected row is drawn in the strong colour while the tree has the keyboard

    using RowFn = std::function<TreeRow(int row)>;
    // y: top of the row; xIcon: where the icon (or the first content) starts, after the arrow.
    using ContentFn = std::function<void(int row, const TreeRow& info, float y, float xIcon)>;

    void draw(Painter& p, const Rect& panel, const Rect& list, float scroll, int count, const RowFn& row, const ContentFn& content) const;
    // The row under (px, py) in the list, or -1.
    int rowAt(const Rect& list, float scroll, float px, float py, int count) const;
};

struct TreeKey {
    enum class Kind { None, Select, Expand, Collapse, Activate } kind = Kind::None;
    int index = -1;               // the row concerned
    bool parent = false;          // Select: the parent of that row instead (the tree does not know it; the program does)
};
// Keyboard navigation: arrows, Home / End, PageUp / PageDown, Enter. `cur` is the selected row (-1: none); `row` its description.
TreeKey treeKey(const KeyEvent& k, int cur, int count, const TreeRow* row);

// ---------------------------------------------------------------- tab strip

// One tab to draw. The program lays the tabs out (and animates them); the strip draws them.
struct Tab {
    Rect rect, close;             // the tab, and the box of its close button
    std::string name;
    float alpha = 1;              // fades a tab that is opening, closing or dragged
    bool live = true;             // false: a ghost (a closing tab sliding away): no close button
    bool active = false, hover = false, modified = false, overClose = false, dragged = false;
    int index = -1;               // position among the live tabs (-1 for a ghost)
    const void* key = nullptr;    // the program's identity for the tab (e.g. its document)
};

struct TabStyle {
    Color stripBg = Color::rgb(0x060709), activeBg = Color::rgb(0x0a0b0d), hoverBg = Color::rgb(0x15171b);
    Color activeText = Color::rgb(0xb4b8c1);   // the active tab of a pane that has no keyboard focus
    float iconSize = 16;                       // of the file icon
    int closeSize = 10;                        // of the close cross
};

// The model of a tab strip: animated widths and positions (tabs grow in, closed tabs shrink away as ghosts), shrinking and a
// scrolling window when there are too many, hit-testing and the drop position of a dragged tab. The program lists its tabs
// (sync), positions them (layout), advances the animation (step) and draws `placed` with drawTabs.
class TabBar {
public:
    struct Item { const void* key; std::string name; };
    struct Hit { Rect tab, close; };
    std::vector<Tab> placed;    // after layout(): every tab to draw, ghosts included, with its rectangles and fade
    std::vector<Hit> hits;      // after layout(): one per live tab in order (a tab scrolled out of the window sits far off-screen)

    // `naturalWidth(name)` is the width a tab wants. `snap`: no animation (first frame, reduced motion).
    void sync(const std::vector<Item>& tabs, const std::function<float(const std::string&)>& naturalWidth, bool snap);
    void layout(const Rect& strip, float scale, const void* current, bool snap);
    bool step(float dt, bool snap);   // true while something still moves
    void wheel(int dir) { first_ = std::max(0, first_ + (dir > 0 ? 1 : -1)); wheeled_ = true; }
    int tabAt(float x, float y) const;                              // live index under the point, -1 for none
    bool onClose(int index, float x, float y) const { return index >= 0 && index < static_cast<int>(hits.size()) && hits[static_cast<std::size_t>(index)].close.contains(x, y); }
    // Where a tab dragged to x would go among the live tabs, not counting live tab `skip` (the dragged one, -1 for none).
    int dropIndex(float x, int skip) const;
    // The x of the insertion marker for dropIndex() = insertAt.
    float markerX(const Rect& strip, float scale, int insertAt, int skip) const;

private:
    struct Anim {
        const void* key = nullptr;
        const void* anchor = nullptr;   // ghosts: the tab they sat behind
        std::string name;
        float x = -1, tx = 0, w = 0, target = 0;
        bool ghost = false;             // closed tab still shrinking away
        bool used = false;
    };
    std::vector<Anim> anim_;
    int first_ = 0;                     // first visible tab when there are more than fit
    const void* lastCur_ = nullptr;
    bool wheeled_ = false;              // the user scrolled the strip: stop forcing the current tab into view
};

// Draws a row of tabs over the strip. `icon(x, y, name, alpha)` draws a tab's icon; `closeIcon(x, y, size, colour)` the cross.
void drawTabs(Painter& p, const Rect& strip, const std::vector<Tab>& tabs, bool paneFocused, const TabStyle& style,
              const std::function<void(float x, float y, const std::string& name, float alpha)>& icon,
              const std::function<void(float x, float y, int size, Color c)>& closeIcon);

// ---------------------------------------------------------------- tooltip

// A tooltip with a name and a shortcut below the point (x, y), kept left of `right` (with an 8 px margin).
Rect tooltip(Painter& p, float x, float y, float right, std::string_view name, std::string_view keys);

// ---------------------------------------------------------------- text fields (the model is darksister.lineedit)

// Byte offset in `text` whose caret position is nearest to relX (pixels from the start of the text, UI font).
std::size_t caretFromX(FontAtlas& font, std::string_view text, float relX);
// The selection of a field whose visible text starts at byte `start` and x0, clipped at maxX, on the row [y, y + h).
void fieldSelection(Painter& p, const LineEdit& t, std::size_t start, float x0, float maxX, float y, float h);

// ---------------------------------------------------------------- terminal view (the model is darksister.terminal)

struct TerminalStyle {
    Color fg = Color::rgb(0xd1d4da), bg = Color::rgb(0x0b0c0f);   // default colours of the program's text
    Color selection = Color::rgb(0x3a4152);
    Color cursor = Color::rgb(0xe0454d);
    Color boldFg = Color::rgb(0xffffff);                           // bold text in the default colour
    std::uint32_t inverseBg = 0xFF000000u | 0xcdd0d6u;             // inverse video of the default colour
};
// Selected cells in absolute rows (Terminal::absRow numbering), inclusive at both ends, in either order.
struct TerminalSelection { int anchorRow = 0, anchorCol = 0, row = 0, col = 0; };
enum class TerminalCursor { None, Block, Outline };   // Block: focused and blinking on; Outline: not focused

// Draws the grid of `term` scrolled back by `scroll` lines with its top-left cell at (x, y).
void drawTerminal(Painter& p, const Terminal& term, float x, float y, float cellW, float lineH, int scroll,
                  const TerminalSelection* sel, TerminalCursor cursor, const TerminalStyle& style);

}  // namespace darksister::ui
