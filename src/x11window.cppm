// SPDX-License-Identifier: MIT
// darksister.x11window - a window on an X11 display, built on darksister.x11 (no Xlib, no xcb). It is the X11 side of `Window`
// (see darksister.wayland): the same callbacks, the same coordinates (logical pixels), drawn with the CPU renderer and put on screen
// with PutImage. There is no GPU path on X11: a Vulkan surface for X11 needs libxcb, which darksister does not use.
export module darksister.x11window;
import std;
import darksister.input;
import darksister.compose;
import darksister.geometry;
import darksister.x11;

export namespace darksister {

class X11Window {
public:
    // Opens a window of `width` x `height` logical pixels. The scale comes from forceScale (> 0), else Xft.dpi / 96 of the X resources.
    static std::expected<std::unique_ptr<X11Window>, std::string> open(WindowCallbacks& callbacks, std::string_view title, int width, int height,
                                                                         std::string_view appId, float forceScale, bool allowAlpha = true);
    ~X11Window();

    int fd() const { return conn_.fd(); }
    x11::Id windowId() const { return win_; }
    // Blur behind the window: the KDE property (KWin on X11, and compositors that copy it); ignored by others. Needs hasAlpha().
    void setBlur(bool on);
    bool hasAlpha() const { return argb_; }   // translucent window: frames are premultiplied RGBA and the alpha reaches the compositor   // (for tests that look at the window from outside)
    bool hasPending() { return conn_.peekEvent() != nullptr; }
    bool dispatch();                                   // handles every event that has arrived; false once the window is closed or the display is gone

    int width() const { return width_; }
    int height() const { return height_; }
    float scale() const { return scale_; }
    bool configured() const { return configured_; }
    bool maximized() const { return maximized_; }
    bool fullscreen() const { return fullscreen_; }
    bool focused() const { return focused_; }
    bool shiftDown() const { return (modifiers_ & 1) != 0; }
    bool ctrlDown() const { return (modifiers_ & 4) != 0; }

    void setTitle(std::string_view title);
    void setIcon(const std::vector<std::uint32_t>& argb, int size);
    // `rgba` is width * height RGBA8 pixels; the window has no alpha, so the alpha channel is ignored.
    bool presentPixels(std::span<const std::uint8_t> rgba, int width, int height);
    // Only `damage` differs from the frame sent before (the cached copy is brought up to date there and just that part is sent).
    bool presentPixels(std::span<const std::uint8_t> rgba, int width, int height, std::span<const IRect> damage);
    void startMove();
    void startResize(Edge e);
    void setMaximized();
    void toggleMaximize();
    void toggleFullscreen();
    void minimize();
    void setCursor(Cursor c);
    void setClipboard(std::string text);
    std::string clipboard();

private:
    X11Window(WindowCallbacks& cb, x11::Connection conn);   // (out of line: Atoms is incomplete here)

    struct Atoms;
    void handle(const x11::Event& e);
    void handleKey(const x11::Event& e, bool pressed);
    void readWmState();
    std::size_t incrChunk() const;   // the size of one piece of an INCR transfer
    void sendToRoot(x11::Id type, std::array<std::uint32_t, 5> data);
    void repaint(int x, int y, int w, int h);
    std::uint32_t keysymFor(int keycode, int state, bool* lockApplied = nullptr) const;
    void loadKeymap();

    WindowCallbacks& cb_;
    x11::Connection conn_;
    x11::Id win_ = 0, gc_ = 0, fontCursor_ = 0;
    std::unique_ptr<Atoms> atoms_;
    int width_ = 0, height_ = 0, physW_ = 0, physH_ = 0;   // logical and physical size
    float scale_ = 1;
    bool configured_ = false, closed_ = false, maximized_ = false, fullscreen_ = false, focused_ = false, bgra_ = true;
    Compose compose_{environmentLocale()};
    struct Transfer {   // a clipboard answer too large for one property: sent in pieces (ICCCM INCR) as the requestor reads them
        x11::Id requestor = 0, property = 0, type = 0;
        std::size_t offset = 0;
    };
    std::vector<Transfer> transfers_;
    x11::Id dndSource_ = 0;       // XDND: the window a drag comes from
    bool dndUris_ = false;        // ... and it offers text/uri-list
    int dndVersion_ = 0;
    void dndEnter(const x11::Event& e);
    void dndDrop(const x11::Event& e);
    std::uint8_t depth_ = 24;
    bool argb_ = false;   // the window has a 32 bit visual with alpha (a compositing manager is running)
    int modifiers_ = 0;
    x11::Connection::KeyMap keymap_;
    std::vector<std::uint8_t> frame_;                      // the last frame, as sent (BGRX), to answer Expose events
    int frameW_ = 0, frameH_ = 0;
    int exposeX0_ = 0, exposeY0_ = 0, exposeX1_ = 0, exposeY1_ = 0;
    bool repeatNext_ = false;
    std::array<x11::Id, 11> cursors_{};
    Cursor cursor_ = Cursor::Default;
    std::string clipboardText_;
    bool ownsClipboard_ = false;
    std::uint32_t lastTime_ = 0;                           // the server time of the latest input event (for selections)
};

}  // namespace darksister
