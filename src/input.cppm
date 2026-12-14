// SPDX-License-Identifier: MIT
// darksister.input — platform-independent input event types.
export module darksister.input;
import std;

export namespace darksister {

enum class Key : std::uint8_t {
    None, Char, Left, Right, Up, Down, Home, End, PageUp, PageDown,
    Backspace, Delete, Enter, Tab, Escape, Insert, F1, F2, F3, F4, F5,
    F6, F7, F8, F9, F10, F11, F12,  // keep >= F6 contiguous: the app treats them as global shortcuts
};

struct KeyEvent {
    Key key = Key::None;
    char32_t ch = 0;   // for Key::Char: the lower-cased character of the key (for shortcuts)
    std::string text;  // text to insert (UTF-8); empty when ctrl/alt/super are held
    bool ctrl = false, shift = false, alt = false, super = false;
    bool repeat = false;
};

enum class Button : std::uint8_t { Left, Middle, Right };

enum class Cursor : std::uint8_t {
    Default, Text, Hand, ResizeN, ResizeS, ResizeW, ResizeE, ResizeNW, ResizeNE, ResizeSW, ResizeSE,
};

// What a window reports to the program. Every window backend (Wayland, X11) fills these in; all coordinates are logical pixels.
struct WindowCallbacks {
    // `scale` is the factor from logical to physical pixels: 1, 1.25, 1.5, 2 ... A buffer for the window is round(size * scale) pixels.
    std::function<void(int w, int h, float scale)> onResize;
    std::function<void(const KeyEvent&)> onKey;
    std::function<void(float x, float y)> onPointerMove;
    std::function<void(Button, bool pressed, float x, float y)> onPointerButton;
    // dyPx/dxPx: smooth (touchpad) distance; stepsY/stepsX: wheel notches. Positive = down/right.
    std::function<void(float dxPx, float dyPx, int stepsX, int stepsY)> onScroll;
    // The fingers were lifted after a touchpad scroll (for momentum). Wayland only.
    std::function<void()> onScrollStop;
    // Two-finger pinch on a touchpad, at the pointer. `factor` is the change in size since the last call (1 = none), dx/dy how far the
    // fingers moved together. Wayland only (the pointer-gestures protocol); not every compositor has it.
    std::function<void(float factor, float dxPx, float dyPx)> onPinch;
    std::function<void(bool focused)> onFocus;
    std::function<void()> onClose;
    // Part of the window was uncovered and its pixels are gone (X11 without a compositor): draw a new frame and call Renderer::invalidate().
    // Not called when the library can restore the picture itself (a CPU-rendered frame is kept and sent again).
    std::function<void()> onExpose;
    // Files dropped on the window (absolute paths; X11 XDND with text/uri-list). Not delivered on Wayland yet.
    std::function<void(const std::vector<std::string>&)> onDropFiles;
};

// Values match xdg_toplevel.resize_edge.
enum class Edge : std::uint8_t {
    None = 0, Top = 1, Bottom = 2, Left = 4, TopLeft = 5, BottomLeft = 6, Right = 8, TopRight = 9, BottomRight = 10,
};

}  // namespace darksister
