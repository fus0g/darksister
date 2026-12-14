// SPDX-License-Identifier: MIT
// darksister.wayland — the windowing layer: a native Wayland client (xdg-shell, xkbcommon,
// wl_data_device clipboard, themed cursors, HiDPI with fractional scales such as 125% and 150%).
module;
#include <wayland-client.h>
#include <wayland-cursor.h>
#include <xkbcommon/xkbcommon.h>
#include <xkbcommon/xkbcommon-keysyms.h>
#include "xdg-shell-client-protocol.h"
#include "xdg-decoration-unstable-v1-client-protocol.h"
#include "ext-background-effect-v1-client-protocol.h"
#include "xdg-toplevel-icon-v1-client-protocol.h"
#include "fractional-scale-v1-client-protocol.h"
#include "viewporter-client-protocol.h"
#include "pointer-gestures-unstable-v1-client-protocol.h"
#include <fcntl.h>
#include <poll.h>
#include <sys/mman.h>
#include <sys/timerfd.h>
#include <unistd.h>
export module darksister.wayland;
import std;
import darksister.input;
import darksister.compose;
import darksister.geometry;
import darksister.util;
import darksister.x11window;

export namespace darksister {

// What identifies the program to the compositor: the Wayland app id (it matches the program's .desktop file, which is where
// GNOME and others take the taskbar icon from) and the themed icon name (empty: the app id).
// Which windowing system to use. Auto: Wayland when a compositor answers, X11 otherwise (the DISPLAY of an X server).
enum class WindowBackend { Auto, Wayland, X11 };

struct WindowConfig {
    WindowBackend backend = WindowBackend::Auto;
    std::string appId = "darksister";
    std::string iconName;
    float forceScale = 0;   // > 0: use this scale instead of the compositor's (needs wp_viewporter); for testing 125% on a 100% screen
};

class Window : public WindowCallbacks {
public:
    // The callbacks (onResize, onKey, onPointerMove, onPointerButton, onScroll, onFocus, onClose) are the members of WindowCallbacks;
    // all coordinates are logical pixels.

    Window() = default;
    Window(const Window&) = delete;
    Window& operator=(const Window&) = delete;
    ~Window() { destroy(); }

    std::expected<void, std::string> create(std::string_view title, int width, int height, const WindowConfig& config = {});

    // Dispatches events, waiting at most `timeoutMs` (-1 = forever). False once the window should close.
    bool pump(int timeoutMs);

    // The Wayland handles (null on X11: there is no GPU path there, see supportsAlpha() and Renderer::setSoftwarePresenter).
    void* display() const { return x11_ ? nullptr : display_; }
    void* surface() const { return x11_ ? nullptr : surface_; }
    bool usingX11() const { return x11_ != nullptr; }
    // Can the window be translucent? Wayland can; an X11 window can when a compositing manager runs (it then has a 32 bit visual).
    // Tell the CPU renderer through Renderer::setSoftwarePresenter, or its colours come out premultiplied by an alpha the window ignores.
    bool supportsAlpha() const { return !x11_ || x11_->hasAlpha(); }
    // The X11 window id for Renderer::initX11 (0 on Wayland).
    std::uint32_t x11WindowId() const { return x11_ ? x11_->windowId() : 0; }
    // Asks the compositor to blur whatever is behind the whole window (the app paints translucent chrome
    // and opaque islands on top). No-op when ext-background-effect is unavailable.
    bool blurAvailable() const { return x11_ ? x11_->hasAlpha() : bgfx_mgr_ != nullptr; }
    void updateBlur();
    int width() const { return x11_ ? x11_->width() : width_; }
    int height() const { return x11_ ? x11_->height() : height_; }
    float scale() const { return x11_ ? x11_->scale() : scale_; }
    bool configured() const { return x11_ ? x11_->configured() : configured_; }
    // Frame pacing: ask the compositor for a callback with the next commit. While one is outstanding the
    // window may be hidden/occluded, so the app should not render (see frameWait()).
    void requestFrame();
    void cancelFrame() { if (frameCb_) { wl_callback_destroy(frameCb_); frameCb_ = nullptr; } }
    bool framePending() const { return frameCb_ != nullptr; }
    // Milliseconds since the outstanding frame callback was requested (0 if none).
    long long frameWaitMs() const;
    bool serverDecorations() const { return x11_ ? true : serverDeco_; }   // an X11 window manager decorates the window
    bool maximized() const { return x11_ ? x11_->maximized() : maximized_; }
    bool fullscreen() const { return x11_ ? x11_->fullscreen() : fullscreen_; }
    bool focused() const { return x11_ ? x11_->focused() : focused_; }
    bool shiftDown() const { return x11_ ? x11_->shiftDown() : modActive(XKB_MOD_NAME_SHIFT); }
    bool ctrlDown() const { return x11_ ? x11_->ctrlDown() : modActive(XKB_MOD_NAME_CTRL); }

    // Calls `cb` from pump() whenever `fd` is readable (or hung up). Replaces an existing watch on `fd`.
    void watch(int fd, std::function<void()> cb) {
        unwatch(fd);
        if (fd >= 0) watches_.push_back({fd, std::move(cb)});
    }
    void unwatch(int fd) { std::erase_if(watches_, [fd](const Watch& w) { return w.fd == fd; }); }

    void setTitle(std::string_view t) {
        if (x11_) { x11_->setTitle(t); return; }
        std::string s(t);
        if (toplevel_) xdg_toplevel_set_title(toplevel_, s.c_str());
    }
    // Window icon from pixel data (xdg-toplevel-icon-v1): no installed icon files or .desktop entry needed.
    // `argb` is size*size premultiplied ARGB32 pixels. A no-op if the compositor lacks the protocol.
    void setIcon(const std::vector<std::uint32_t>& argb, int size);

    // Puts a finished frame on the window without a GPU: `rgba` is width * height RGBA8 pixels (premultiplied by alpha, as the CPU
    // renderer produces them), copied into a shared-memory buffer and committed. Two buffers alternate; false when both are still
    // held by the compositor (try again with the next frame) or there is no wl_shm.
    bool presentPixels(std::span<const std::uint8_t> rgba, int width, int height);
    // The same, when only `damage` (physical pixels) differs from the frame shown before: only that is copied and reported to the compositor.
    bool presentPixels(std::span<const std::uint8_t> rgba, int width, int height, std::span<const IRect> damage);
    void startMove() { if (x11_) { x11_->startMove(); return; } if (toplevel_ && seat_) xdg_toplevel_move(toplevel_, seat_, inputSerial_); }
    void startResize(Edge e) {
        if (x11_) { x11_->startResize(e); return; }
        if (toplevel_ && seat_ && e != Edge::None) xdg_toplevel_resize(toplevel_, seat_, inputSerial_, static_cast<std::uint32_t>(e));
    }
    void setMaximized() { if (x11_) { x11_->setMaximized(); return; } if (toplevel_) xdg_toplevel_set_maximized(toplevel_); }
    void toggleMaximize() {
        if (x11_) { x11_->toggleMaximize(); return; }
        if (!toplevel_) return;
        if (maximized_) xdg_toplevel_unset_maximized(toplevel_); else xdg_toplevel_set_maximized(toplevel_);
    }
    void toggleFullscreen() {
        if (x11_) { x11_->toggleFullscreen(); return; }
        if (!toplevel_) return;
        if (fullscreen_) xdg_toplevel_unset_fullscreen(toplevel_); else xdg_toplevel_set_fullscreen(toplevel_, nullptr);
    }
    void minimize() { if (x11_) { x11_->minimize(); return; } if (toplevel_) xdg_toplevel_set_minimized(toplevel_); }

    void setCursor(Cursor c) {
        if (x11_) { x11_->setCursor(c); return; }
        if (c == cursor_) return;
        cursor_ = c;
        applyCursor();
    }

    // ---- clipboard
    void setClipboard(std::string text);

    std::string clipboard();

private:
    bool modActive(const char* name) const {
        return xkbState_ && xkb_state_mod_name_is_active(xkbState_, name, XKB_STATE_MODS_EFFECTIVE) > 0;
    }

    struct Watch {
        int fd;
        std::function<void()> cb;
    };
    std::vector<Watch> watches_;

    struct Output {
        wl_output* output;
        std::uint32_t name;
        int scale = 1;
    };

    // ------------------------------------------------------------ listeners
    // Each listener is built once; unused events get explicit no-ops.

    static const wl_registry_listener& registryListener();

    void onGlobal(wl_registry* reg, std::uint32_t name, const char* iface, std::uint32_t ver);

    static const wl_output_listener& outputListener();

    static const wl_surface_listener& surfaceListener();

    void updateScaleFromOutputs();

    void setScale(int s);

    static const xdg_surface_listener& xdgSurfaceListener();

    static const xdg_toplevel_listener& toplevelListener();

    static const zxdg_toplevel_decoration_v1_listener& decorationListener();

    // ------------------------------------------------------------ seat
    static const wl_seat_listener& seatListener();

    static const wl_pointer_listener& pointerListener();
    static const zwp_pointer_gesture_pinch_v1_listener& pinchListener();
    void attachPinch();   // once there is both a pointer and the gestures global
    void dropPinch();

    static const wl_keyboard_listener& keyboardListener();

    void handleKey(std::uint32_t code, bool pressed);

    void stopRepeat() {
        repeatCode_ = 0;
        itimerspec its{};
        if (repeatFd_ >= 0) timerfd_settime(repeatFd_, 0, &its, nullptr);
    }

    // ------------------------------------------------------------ cursor
    void loadCursorTheme();

    void applyCursor();

    // ------------------------------------------------------------ clipboard
    static const wl_data_offer_listener& offerListener();

    static const wl_data_device_listener& dataDeviceListener();

    static const wl_data_source_listener& dataSourceListener();

    // ------------------------------------------------------------ teardown
    void destroy();

    wl_display* display_ = nullptr;
    wl_registry* registry_ = nullptr;
    wl_compositor* compositor_ = nullptr;
    wl_shm* shm_ = nullptr;
    xdg_wm_base* wm_base_ = nullptr;
    wl_seat* seat_ = nullptr;
    wl_pointer* pointer_ = nullptr;
    zwp_pointer_gestures_v1* gestures_ = nullptr;
    zwp_pointer_gesture_pinch_v1* pinch_ = nullptr;
    double pinchScale_ = 1;            // the last scale of the pinch in progress (the protocol counts from its start)
    bool scrollFinger_ = false, scrollStopped_ = false;
    wl_keyboard* keyboard_ = nullptr;
    wl_data_device_manager* data_mgr_ = nullptr;
    wl_data_device* data_device_ = nullptr;
    wl_data_source* source_ = nullptr;
    wl_data_offer* offer_ = nullptr;
    zxdg_decoration_manager_v1* decoration_mgr_ = nullptr;
    ext_background_effect_manager_v1* bgfx_mgr_ = nullptr;
    xdg_toplevel_icon_manager_v1* icon_mgr_ = nullptr;
    ext_background_effect_surface_v1* bgfx_ = nullptr;
    int blurW_ = 0, blurH_ = 0;
    bool blurSent_ = false;
    zxdg_toplevel_decoration_v1* decoration_ = nullptr;
    wl_surface* surface_ = nullptr;
    xdg_surface* xdg_surface_ = nullptr;
    xdg_toplevel* toplevel_ = nullptr;
    std::uint32_t compositorVersion_ = 1;

    std::vector<Output> outputs_;
    std::vector<wl_output*> entered_;
    bool usePreferredScale_ = false;
    float scale_ = 1;                 // what the program sees: the factor from logical to physical pixels
    int intScale_ = 1;                // the whole-number scale the compositor reports (wl_output / preferred_buffer_scale)
    int fractional120_ = 0;           // wp_fractional_scale's preferred scale in 120ths (0: none sent)
    float forcedScale_ = 0;
    bool usingViewport_ = false;      // fractional mode: buffer scale 1, the viewport maps the buffer to the logical size
    wp_fractional_scale_manager_v1* fscaleMgr_ = nullptr;
    wp_fractional_scale_v1* fscale_ = nullptr;
    wp_viewporter* viewporter_ = nullptr;
    wp_viewport* viewport_ = nullptr;
    void applyScale();
    void setIntScale(int s) { intScale_ = s; applyScale(); }
    int cursorScale() const { return std::max(1, static_cast<int>(std::ceil(scale_))); }
    int width_ = 1280, height_ = 800;
    int pendingW_ = 0, pendingH_ = 0;
    bool pendingMaximized_ = false, pendingFullscreen_ = false, pendingActivated_ = false;
    wl_callback* frameCb_ = nullptr;
    std::chrono::steady_clock::time_point frameAsked_{};
    std::string iconName_;
    Compose compose_{environmentLocale()};
    std::unique_ptr<X11Window> x11_;   // the X11 backend, when that is the windowing system in use
    std::expected<void, std::string> createX11(std::string_view title, int width, int height, const WindowConfig& config);
    struct ShmBuffer { wl_buffer* buffer = nullptr; bool busy = false; IRect stale; };   // stale: where it differs from the newest frame
    std::array<ShmBuffer, 2> shmBuffers_{};
    void* shmMap_ = nullptr;
    std::size_t shmBytes_ = 0;
    int shmW_ = 0, shmH_ = 0;
    void destroyShmBuffers();
    bool maximized_ = false, fullscreen_ = false, focused_ = false, configured_ = false, closed_ = false,
         serverDeco_ = false;

    xkb_context* xkb_ = nullptr;
    xkb_keymap* keymap_ = nullptr;
    xkb_state* xkbState_ = nullptr;
    int repeatFd_ = -1;
    int repeatRate_ = 25, repeatDelay_ = 400;
    std::uint32_t repeatCode_ = 0;
    KeyEvent repeatEvent_;
    std::uint32_t inputSerial_ = 0, pointerSerial_ = 0;

    float px_ = 0, py_ = 0, axisX_ = 0, axisY_ = 0;
    int stepsX_ = 0, stepsY_ = 0;

    wl_cursor_theme* theme_ = nullptr;
    wl_surface* cursorSurface_ = nullptr;
    Cursor cursor_ = Cursor::Default;

    std::string clipboard_;
    std::vector<std::string> pendingMimes_, offerMimes_;
};

}  // namespace darksister
