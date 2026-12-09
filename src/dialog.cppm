// SPDX-License-Identifier: MIT
// darksister.dialog - what a modal dialog is made of: the dimmed backdrop and centred panel, hit regions with hover and
// double-click, and the controls (buttons, text fields, check boxes, option chips, action rows). The program decides what is
// in the dialog and what each id does; the dialog widgets draw, record where the pointer can hit, and nothing else.
export module darksister.dialog;
import std;
import darksister.draw;
import darksister.font;
import darksister.icons;
import darksister.geometry;
import darksister.lineedit;
import darksister.widgets;

export namespace darksister::ui {

struct DialogStyle {
    Color accent = Color::rgb(0xc0272d), onAccent = Color::rgb(0xffffff), text = Color::rgb(0xd1d4da), dim = Color::rgb(0x8a8e98), placeholder = Color::rgb(0x5c6070);
    Color caret = Color::rgb(0xe0454d), error = Color::rgb(0xf2777a);
    Color backdrop = Color{0, 0, 0, 150};
    Color pillIdle = Color::rgb(0x0a0b0d), pillHot = Color::rgb(0x15171b);   // inside of an outlined button
    Color fieldBg = Color::rgb(0x07080a), chipBg = Color::rgb(0x111317);
    Color sideBg = Color::rgb(0x0e0f12), mainBg = Color::rgb(0x0a0b0d);      // the two islands of a split dialog
    Color rowSel = Color::rgb(0x2a1417), rowHover = Color::rgb(0x15171b);
};

// The regions of the current frame that react to the pointer, topmost last. Clear it at the start of each draw.
class Hits {
public:
    int hover = -1;   // the id under the pointer (set by pointerMoved)
    void clear() { regions_.clear(); }
    void add(const Rect& r, int id) { regions_.push_back({r, id}); }
    // The id of the topmost region containing the point; -1 for none.
    int at(float x, float y) const {
        for (auto it = regions_.rbegin(); it != regions_.rend(); ++it) if (it->r.contains(x, y)) return it->id;
        return -1;
    }
    // Updates `hover`; true when it changed (the frame needs redrawing).
    bool pointerMoved(float x, float y) { const int id = at(x, y); if (id == hover) return false; hover = id; return true; }
    bool hot(int id) const { return hover == id; }
    Rect rect(int id) const { for (const auto& h : regions_) if (h.id == id) return h.r; return {}; }
    struct Press { int id; bool doubleClick; };
    // A press at the point: the id hit and whether it is the second press on the same id within 420 ms.
    Press press(float x, float y) {
        const auto now = std::chrono::steady_clock::now();
        const int id = at(x, y);
        const bool dbl = id >= 0 && id == lastId_ && now - lastTime_ < std::chrono::milliseconds(420);
        lastTime_ = now;
        lastId_ = id;
        return {id, dbl};
    }

private:
    struct Region { Rect r; int id; };
    std::vector<Region> regions_;
    std::chrono::steady_clock::time_point lastTime_{};
    int lastId_ = -1;
};

// The id recorded for the panel itself: clicks inside the dialog that hit nothing else are swallowed (never reach the backdrop).
constexpr int kPanelId = -2;

// Dims everything in `area` (part of the scene the glass blurs).
void dimBackdrop(Painter& p, const DialogStyle& st, const Rect& area);
// The centred panel of a dialog `w` x `h` (unscaled) in `area`, kept 60 / 80 px from the edges; recorded as a region that
// swallows clicks (kPanelId).
Rect modalPanel(Hits& hits, const Rect& area, float scale, float w, float h);

// Two rounded islands side by side (a sidebar `sideW` wide and the main part) filling `r`.
void splitPanel(Painter& p, const DialogStyle& st, const Rect& r, float sideW);

// A button: filled with the accent when primary, outlined otherwise; with an optional leading icon glyph.
void button(Painter& p, Hits& hits, const DialogStyle& st, const Rect& r, std::string_view label, int id, bool primary, char32_t icon = 0);
// A single-line text field. `visibleStart` scrolling keeps the caret in view. `caretOn` blinks it.
void textField(Painter& p, Hits& hits, const DialogStyle& st, const Rect& r, const LineEdit& t, bool focused, int id, std::string_view placeholder, bool caretOn);
void checkbox(Painter& p, Hits& hits, const DialogStyle& st, const Rect& r, bool on, std::string_view label, int id);
// One option of a group of choices (the language standard): returns its width so the caller can lay the next one out.
float chip(Painter& p, Hits& hits, const DialogStyle& st, float x, float y, std::string_view label, int id, bool on);
// A wide outlined action row: an icon, a label and a shortcut on the right.
void actionRow(Painter& p, Hits& hits, const DialogStyle& st, const Rect& r, std::string_view label, std::string_view keys, int id, char32_t icon, bool primary);

// ---- settings-page controls. `live` false draws the control without a hit region (a row scrolled partly out of view).

// An on/off switch with a knob.
void toggle(Painter& p, Hits& hits, const DialogStyle& st, const Rect& r, bool on, int id, bool live = true);
// A small round outlined button with an icon (the minus and plus of a stepper).
void roundButton(Painter& p, Hits& hits, const DialogStyle& st, const Rect& r, char32_t glyph, int id, bool live = true);
// A "- value +" number stepper in a row [rowY, rowY + rowH) ending at xRight; minus is idMinus, plus is idPlus. Returns its left x.
float stepper(Painter& p, Hits& hits, const DialogStyle& st, float xRight, float rowY, float rowH, std::string_view value, int idMinus, int idPlus, bool live = true);
// A flat round icon button that only shows a background under the pointer (reset to default, clear).
void flatIconButton(Painter& p, Hits& hits, const DialogStyle& st, const Rect& r, char32_t glyph, int id);
// A row of a section list: tinted when selected, lighter under the pointer.
void sectionRow(Painter& p, Hits& hits, const DialogStyle& st, const Rect& r, std::string_view label, int id, bool selected);

}  // namespace darksister::ui
