// SPDX-License-Identifier: MIT
// x11window - implementation of module darksister.x11window.
module;
#include <xkbcommon/xkbcommon.h>
#include <xkbcommon/xkbcommon-keysyms.h>
module darksister.x11window;
import std;
import darksister.geometry;
import darksister.util;

namespace darksister {

struct X11Window::Atoms {
    x11::Id protocols = 0, deleteWindow = 0, netWmName = 0, utf8 = 0, netWmState = 0, maxVert = 0, maxHorz = 0, fullscreen = 0, netWmIcon = 0,
            moveResize = 0, changeState = 0, incr = 0, xdndAware = 0, xdndEnter = 0, xdndPosition = 0, xdndStatus = 0, xdndLeave = 0, xdndDrop = 0, xdndFinished = 0,
            xdndSelection = 0, xdndTypeList = 0, xdndActionCopy = 0, uriList = 0, dndProp = 0, clipboard = 0, targets = 0, text = 0, selProp = 0, netWmPing = 0, wmClass = 0, atom = 0, cardinal = 0, string = 0;
};

namespace {

constexpr x11::Id kWmName = 39, kWmNormalHints = 40, kWmSizeHints = 41, kResourceManager = 23, kString = 31, kAtomType = 4, kCardinal = 6;
constexpr std::uint32_t kRootMask = (1u << 19) | (1u << 20);   // SubstructureNotify | SubstructureRedirect: what the window manager listens to on the root

std::vector<std::uint8_t> bytesOf(const std::vector<std::uint32_t>& v) {
    std::vector<std::uint8_t> out(v.size() * 4);
    std::memcpy(out.data(), v.data(), out.size());
    return out;
}

float xftScale(x11::Connection& c) {
    const auto p = c.getProperty(c.screen().root, kResourceManager, kString);
    if (!p) return 1.0f;
    const std::string text(p->data.begin(), p->data.end());
    const auto at = text.find("Xft.dpi:");
    if (at == std::string::npos) return 1.0f;
    const float dpi = std::strtof(text.c_str() + at + 8, nullptr);
    if (dpi < 96.0f || dpi > 1000.0f) return 1.0f;
    return std::clamp(std::round(dpi / 96.0f * 4.0f) / 4.0f, 1.0f, 4.0f);   // quarter steps: 120 dpi is 125%, 144 is 150%
}

}  // namespace

std::expected<std::unique_ptr<X11Window>, std::string> X11Window::open(WindowCallbacks& callbacks, std::string_view title, int width, int height,
                                                                        std::string_view appId, float forceScale, bool allowAlpha) {
    auto c = x11::Connection::open();
    if (!c) return std::unexpected(c.error());
    std::unique_ptr<X11Window> w(new X11Window(callbacks, std::move(*c)));
    x11::Connection& conn = w->conn_;
    const x11::Screen& sc = conn.screen();
    auto format32 = [&](int depth) {
        const auto f = std::ranges::find_if(conn.setup().formats, [&](const x11::PixmapFormat& p) { return p.depth == depth; });
        return f != conn.setup().formats.end() && f->bitsPerPixel == 32 && conn.setup().imageByteOrder == 0;
    };
    if (sc.rootDepth != 24 && sc.rootDepth != 30 && sc.rootDepth != 32)
        return std::unexpected(std::format("the X screen has depth {}: only 24 bit colour (and 30 / 32 bit) is supported", sc.rootDepth));
    // The window's own depth is always 24 or 32 whatever the screen runs at: a 30 bit (10 bit per channel) screen still offers
    // 24 bit visuals, and the window's contents are converted by the server.
    x11::Id visual = 0;
    for (const x11::Depth& d : sc.depths)
        for (const x11::Visual& v : d.visuals)
            if (d.depth == 24 && v.cls == 4 && v.redMask == 0xFF0000 && v.greenMask == 0xFF00 && v.blueMask == 0xFF && !visual) visual = v.id;
    if (!visual || !format32(24)) return std::unexpected("the X server offers no 24 bit TrueColor visual in a 32 bits per pixel format (least significant byte first)");
    w->depth_ = 24;
    // A translucent window needs a 32 bit visual with alpha and a compositing manager to blend it (_NET_WM_CM_S<screen> has an owner).
    x11::Id argbVisual = 0;
    if (allowAlpha && format32(32)) {
        for (const x11::Depth& d : sc.depths)
            for (const x11::Visual& v : d.visuals)
                if (d.depth == 32 && v.cls == 4 && v.redMask == 0xFF0000 && v.greenMask == 0xFF00 && v.blueMask == 0xFF && !argbVisual) argbVisual = v.id;
        if (argbVisual) {
            const auto cm = conn.internAtom("_NET_WM_CM_S0", true);
            bool composited = false;
            if (cm && *cm) { const auto owner = conn.selectionOwner(*cm); composited = owner && *owner != 0; }
            if (!composited) argbVisual = 0;
        }
    }
    w->atoms_ = std::make_unique<Atoms>();
    Atoms& a = *w->atoms_;
    auto atom = [&](const char* n) { return conn.internAtom(n).value_or(0); };
    a.protocols = atom("WM_PROTOCOLS"); a.deleteWindow = atom("WM_DELETE_WINDOW"); a.netWmName = atom("_NET_WM_NAME"); a.utf8 = atom("UTF8_STRING");
    a.netWmState = atom("_NET_WM_STATE"); a.maxVert = atom("_NET_WM_STATE_MAXIMIZED_VERT"); a.maxHorz = atom("_NET_WM_STATE_MAXIMIZED_HORZ");
    a.fullscreen = atom("_NET_WM_STATE_FULLSCREEN"); a.netWmIcon = atom("_NET_WM_ICON"); a.moveResize = atom("_NET_WM_MOVERESIZE");
    a.changeState = atom("WM_CHANGE_STATE"); a.clipboard = atom("CLIPBOARD"); a.targets = atom("TARGETS"); a.text = atom("TEXT");
    a.incr = atom("INCR"); a.xdndAware = atom("XdndAware"); a.xdndEnter = atom("XdndEnter"); a.xdndPosition = atom("XdndPosition");
    a.xdndStatus = atom("XdndStatus"); a.xdndLeave = atom("XdndLeave"); a.xdndDrop = atom("XdndDrop"); a.xdndFinished = atom("XdndFinished");
    a.xdndSelection = atom("XdndSelection"); a.xdndTypeList = atom("XdndTypeList"); a.xdndActionCopy = atom("XdndActionCopy");
    a.uriList = atom("text/uri-list"); a.dndProp = atom("DARKSISTER_DND");
    a.selProp = atom("DARKSISTER_SELECTION"); a.netWmPing = atom("_NET_WM_PING"); a.wmClass = 67; a.atom = kAtomType; a.cardinal = kCardinal; a.string = kString;

    w->scale_ = forceScale > 0 ? forceScale : xftScale(conn);
    w->width_ = width;
    w->height_ = height;
    w->physW_ = physical(width, w->scale_);
    w->physH_ = physical(height, w->scale_);
    w->loadKeymap();

    w->win_ = conn.newId();
    x11::WindowParams wp;
    wp.width = static_cast<std::uint16_t>(w->physW_); wp.height = static_cast<std::uint16_t>(w->physH_);
    wp.visual = visual;
    wp.depth = 24;
    if (argbVisual) {   // translucent: its own colormap, a zero border pixel (the depth differs from the root's) and background pixel
        w->argb_ = true; w->depth_ = 32;
        wp.visual = argbVisual; wp.depth = 32; wp.borderPixel = true;
        wp.colormap = conn.newId();
        conn.createColormap(wp.colormap, sc.root, argbVisual);
    } else if (visual != sc.rootVisual) {
        wp.borderPixel = true;
        wp.colormap = conn.newId();
        conn.createColormap(wp.colormap, sc.root, visual);
    }
    wp.eventMask = x11::mask::KeyPress | x11::mask::KeyRelease | x11::mask::ButtonPress | x11::mask::ButtonRelease | x11::mask::EnterWindow |
                   x11::mask::LeaveWindow | x11::mask::PointerMotion | x11::mask::Exposure | x11::mask::StructureNotify | x11::mask::FocusChange |
                   x11::mask::PropertyChange;
    conn.createWindow(w->win_, wp);
    w->gc_ = conn.newId();
    conn.createGC(w->gc_, w->win_);
    w->fontCursor_ = conn.newId();
    conn.openFont(w->fontCursor_, "cursor");

    // identity and behaviour for the window manager
    {
        const std::string cls = std::string(appId) + std::string(1, '\0') + std::string(appId) + std::string(1, '\0');
        conn.changeProperty(w->win_, a.wmClass, kString, 8, std::span<const std::uint8_t>(reinterpret_cast<const std::uint8_t*>(cls.data()), cls.size()));
        const std::uint32_t proto[] = {a.deleteWindow, a.netWmPing};
        conn.changeProperty(w->win_, a.protocols, a.atom, 32, std::span<const std::uint8_t>(reinterpret_cast<const std::uint8_t*>(proto), sizeof proto));
        std::vector<std::uint32_t> hints(18, 0);
        hints[0] = 16;   // PMinSize
        hints[5] = static_cast<std::uint32_t>(physical(480, w->scale_)); hints[6] = static_cast<std::uint32_t>(physical(320, w->scale_));
        conn.changeProperty(w->win_, kWmNormalHints, kWmSizeHints, 32, bytesOf(hints));
        w->setTitle(title);
        const std::uint32_t dndVersion = 5;   // we take file drops (XDND version 5)
        conn.changeProperty(w->win_, a.xdndAware, a.atom, 32, std::span<const std::uint8_t>(reinterpret_cast<const std::uint8_t*>(&dndVersion), 4));
    }
    conn.mapWindow(w->win_);
    const auto deadline = std::chrono::steady_clock::now() + std::chrono::milliseconds(1500);
    while (!w->configured_ && std::chrono::steady_clock::now() < deadline) {
        if (auto e = conn.nextEvent(100)) w->handle(*e);
        if (!conn.alive()) return std::unexpected("the X server closed the connection");
    }
    w->configured_ = true;
    w->readWmState();
    return w;
}

X11Window::X11Window(WindowCallbacks& cb, x11::Connection conn) : cb_(cb), conn_(std::move(conn)) {}

X11Window::~X11Window() {
    if (conn_.alive() && win_) {
        conn_.destroyWindow(win_);
        if (gc_) conn_.freeGC(gc_);
    }
}

void X11Window::loadKeymap() {
    if (auto km = conn_.keyboardMapping()) keymap_ = std::move(*km);
}

bool X11Window::dispatch() {
    while (auto e = conn_.nextEvent(0)) handle(*e);
    if (exposeX1_ > exposeX0_) {
        repaint(exposeX0_, exposeY0_, exposeX1_ - exposeX0_, exposeY1_ - exposeY0_);
        exposeX0_ = exposeY0_ = exposeX1_ = exposeY1_ = 0;
    }
    for (const x11::Error& err : conn_.takeErrors()) std::println(std::cerr, "{}", err.text());
    return !closed_ && conn_.alive();
}

std::uint32_t X11Window::keysymFor(int keycode, int state, bool*) const {
    const int per = keymap_.perKeycode;
    const std::size_t base = static_cast<std::size_t>((keycode - keymap_.first) * per);
    if (per <= 0 || keycode < keymap_.first || base + static_cast<std::size_t>(per) > keymap_.keysyms.size()) return 0;
    auto at = [&](int level) -> std::uint32_t { return level < per ? keymap_.keysyms[base + static_cast<std::size_t>(level)] : 0; };
    const bool shift = (state & 1) != 0, lock = (state & 2) != 0, numlock = (state & 0x10) != 0, altgr = (state & 0x80) != 0;
    const std::uint32_t first = at(0);
    if (first >= XKB_KEY_KP_Space && first <= XKB_KEY_KP_9 && first != XKB_KEY_KP_Enter) {   // the keypad: digits with NumLock, navigation without
        const bool digits = numlock != shift;
        return digits && at(1) ? at(1) : first;
    }
    int level = (altgr ? 2 : 0) + (shift ? 1 : 0);
    std::uint32_t ks = at(level);
    if (!ks && (level & 1)) {   // "a" with no second keysym: the shifted form is the capital letter (core protocol rule)
        ks = xkb_keysym_to_upper(at(level & ~1));
    }
    if (!ks) ks = at(level & ~1);
    if (lock && !shift) {   // Caps Lock capitalises letters only
        const std::uint32_t lowerBase = at(altgr ? 2 : 0);
        if (xkb_keysym_to_upper(lowerBase) != lowerBase) ks = at(altgr ? 3 : 1) ? at(altgr ? 3 : 1) : xkb_keysym_to_upper(lowerBase);
    }
    return ks;
}

void X11Window::handleKey(const x11::Event& e, bool pressed) {
    const int keycode = e.u8(1), state = e.u16(28);
    modifiers_ = state & 0xFF;
    lastTime_ = e.u32(4);
    if (!pressed) {
        // The server repeats a held key as a release immediately followed by a press with the same time: that pair is one repeat
        const x11::Event* next = conn_.peekEvent();
        if (next && next->type() == x11::ev::KeyPress && next->u8(1) == e.u8(1) && next->u32(4) == e.u32(4)) repeatNext_ = true;
        return;
    }
    const std::uint32_t sym = keysymFor(keycode, state);
    if (sym == 0 || !cb_.onKey) { repeatNext_ = false; return; }
    KeyEvent ev;
    ev.ctrl = (state & 4) != 0; ev.shift = (state & 1) != 0; ev.alt = (state & 8) != 0; ev.super = (state & 0x40) != 0;
    ev.repeat = repeatNext_;
    repeatNext_ = false;
    if (!ev.ctrl && !ev.alt && !ev.super) {   // dead keys and Compose sequences
        std::string composed;
        const auto r = compose_.feed(sym, composed);
        if (r == Compose::Result::Swallow) return;
        if (r == Compose::Result::Text) {
            ev.key = Key::Char;
            ev.ch = firstCodePoint(composed);
            ev.text = composed;
            cb_.onKey(ev);
            return;
        }
    }
    switch (sym) {
        case XKB_KEY_Left: case XKB_KEY_KP_Left: ev.key = Key::Left; break;
        case XKB_KEY_Right: case XKB_KEY_KP_Right: ev.key = Key::Right; break;
        case XKB_KEY_Up: case XKB_KEY_KP_Up: ev.key = Key::Up; break;
        case XKB_KEY_Down: case XKB_KEY_KP_Down: ev.key = Key::Down; break;
        case XKB_KEY_Home: case XKB_KEY_KP_Home: ev.key = Key::Home; break;
        case XKB_KEY_End: case XKB_KEY_KP_End: ev.key = Key::End; break;
        case XKB_KEY_Page_Up: case XKB_KEY_KP_Page_Up: ev.key = Key::PageUp; break;
        case XKB_KEY_Page_Down: case XKB_KEY_KP_Page_Down: ev.key = Key::PageDown; break;
        case XKB_KEY_BackSpace: ev.key = Key::Backspace; break;
        case XKB_KEY_Delete: case XKB_KEY_KP_Delete: ev.key = Key::Delete; break;
        case XKB_KEY_Return: case XKB_KEY_KP_Enter: ev.key = Key::Enter; break;
        case XKB_KEY_Tab: ev.key = Key::Tab; break;
        case XKB_KEY_ISO_Left_Tab: ev.key = Key::Tab; ev.shift = true; break;
        case XKB_KEY_Escape: ev.key = Key::Escape; break;
        case XKB_KEY_Insert: case XKB_KEY_KP_Insert: ev.key = Key::Insert; break;
        case XKB_KEY_F1: ev.key = Key::F1; break; case XKB_KEY_F2: ev.key = Key::F2; break; case XKB_KEY_F3: ev.key = Key::F3; break;
        case XKB_KEY_F4: ev.key = Key::F4; break; case XKB_KEY_F5: ev.key = Key::F5; break; case XKB_KEY_F6: ev.key = Key::F6; break;
        case XKB_KEY_F7: ev.key = Key::F7; break; case XKB_KEY_F8: ev.key = Key::F8; break; case XKB_KEY_F9: ev.key = Key::F9; break;
        case XKB_KEY_F10: ev.key = Key::F10; break; case XKB_KEY_F11: ev.key = Key::F11; break; case XKB_KEY_F12: ev.key = Key::F12; break;
        default: {
            const char32_t cp = xkb_keysym_to_utf32(xkb_keysym_to_lower(sym));
            if (cp == 0) return;   // modifier keys and the like
            ev.key = Key::Char;
            ev.ch = cp;
        }
    }
    if (ev.key == Key::Char && !ev.ctrl && !ev.alt && !ev.super) {
        const char32_t t = xkb_keysym_to_utf32(sym);
        if (t >= 0x20 && t != 0x7f) appendUtf8(ev.text, t);
    }
    cb_.onKey(ev);
}

void X11Window::handle(const x11::Event& e) {
    using namespace x11::ev;
    const float s = scale_;
    switch (e.type()) {
        case KeyPress: handleKey(e, true); break;
        case KeyRelease: handleKey(e, false); break;
        case ButtonPress: case ButtonRelease: {
            const bool pressed = e.type() == ButtonPress;
            modifiers_ = e.u16(28) & 0xFF;
            lastTime_ = e.u32(4);
            const float x = static_cast<float>(e.i16(24)) / s, y = static_cast<float>(e.i16(26)) / s;
            const int b = e.u8(1);
            if (b >= 1 && b <= 3) { if (cb_.onPointerButton) cb_.onPointerButton(b == 1 ? Button::Left : b == 2 ? Button::Middle : Button::Right, pressed, x, y); }
            else if (pressed && b >= 4 && b <= 7 && cb_.onScroll) {   // the wheel: buttons 4 and 5 are up and down, 6 and 7 left and right
                const int sx = b == 6 ? -1 : b == 7 ? 1 : 0, sy = b == 4 ? -1 : b == 5 ? 1 : 0;
                cb_.onScroll(static_cast<float>(sx) * 10, static_cast<float>(sy) * 10, sx, sy);
            }
            break;
        }
        case MotionNotify: case EnterNotify: {
            modifiers_ = e.u16(28) & 0xFF;
            if (cb_.onPointerMove) cb_.onPointerMove(static_cast<float>(e.i16(24)) / s, static_cast<float>(e.i16(26)) / s);
            break;
        }
        case FocusIn: case FocusOut: {
            const int detail = e.u8(1);
            if (detail == 5 || detail == 6 || e.u8(8) == 1 || e.u8(8) == 2) break;   // pointer focus, and grabs: not the window's own focus
            const bool in = e.type() == FocusIn;
            if (in != focused_) { focused_ = in; if (cb_.onFocus) cb_.onFocus(in); }
            if (!in) modifiers_ = 0;
            break;
        }
        case ConfigureNotify: {
            const int pw = e.u16(20), ph = e.u16(22);
            configured_ = true;
            if (pw > 0 && ph > 0 && (pw != physW_ || ph != physH_)) {
                physW_ = pw; physH_ = ph;
                width_ = std::max(1, static_cast<int>(std::lround(static_cast<float>(pw) / s)));
                height_ = std::max(1, static_cast<int>(std::lround(static_cast<float>(ph) / s)));
                if (cb_.onResize) cb_.onResize(width_, height_, s);
            }
            break;
        }
        case MapNotify: configured_ = true; break;
        case Expose: {
            const int x = e.u16(8), y = e.u16(10), w = e.u16(12), h = e.u16(14);
            if (exposeX1_ <= exposeX0_) { exposeX0_ = x; exposeY0_ = y; exposeX1_ = x + w; exposeY1_ = y + h; }
            else { exposeX0_ = std::min(exposeX0_, x); exposeY0_ = std::min(exposeY0_, y); exposeX1_ = std::max(exposeX1_, x + w); exposeY1_ = std::max(exposeY1_, y + h); }
            configured_ = true;
            if (frame_.empty() && cb_.onExpose) cb_.onExpose();   // GPU rendering: the program has to draw again
            break;
        }
        case PropertyNotify: {
            const x11::Id window = e.u32(4), atom = e.u32(8);
            if (window == win_ && atom == atoms_->netWmState) { readWmState(); break; }
            if (e.u8(16) != 1) break;   // PropertyDelete: the requestor has read the last piece of an INCR transfer
            const auto it = std::ranges::find_if(transfers_, [&](const Transfer& t) { return t.requestor == window && t.property == atom; });
            if (it == transfers_.end()) break;
            const std::size_t chunk = incrChunk();
            const std::size_t n = std::min(chunk, clipboardText_.size() - std::min(it->offset, clipboardText_.size()));
            conn_.changeProperty(window, atom, it->type, 8, std::span<const std::uint8_t>(reinterpret_cast<const std::uint8_t*>(clipboardText_.data()) + it->offset, n));
            it->offset += n;
            if (n == 0) transfers_.erase(it);   // the empty piece ends the transfer
            break;
        }
        case ClientMessage: {
            const x11::Id mt = e.u32(8);
            if (mt == atoms_->xdndEnter) dndEnter(e);
            else if (mt == atoms_->xdndPosition) {
                const x11::Id src = e.u32(12);
                conn_.sendClientMessage(src, 0, win_, atoms_->xdndStatus, {win_, dndUris_ ? 1u : 0u, 0, 0, dndUris_ ? atoms_->xdndActionCopy : 0u});
            } else if (mt == atoms_->xdndLeave) dndSource_ = 0;
            else if (mt == atoms_->xdndDrop) dndDrop(e);
            else if (e.u32(8) == atoms_->protocols) {
                if (e.u32(12) == atoms_->deleteWindow) { if (cb_.onClose) cb_.onClose(); else closed_ = true; }
                else if (e.u32(12) == atoms_->netWmPing) {   // the window manager asks whether we are alive: send the message back to the root
                    x11::Event reply = e;
                    reply.raw[0] = x11::ev::ClientMessage;
                    std::memcpy(&reply.raw[4], &conn_.screen().root, 4);
                    conn_.sendEvent(conn_.screen().root, false, kRootMask, reply.raw);
                }
            }
            break;
        }
        case DestroyNotify: closed_ = true; break;
        case MappingNotify: if (e.u8(4) == 1) loadKeymap(); break;
        case SelectionClear: ownsClipboard_ = false; break;
        case SelectionRequest: {
            const x11::Id requestor = e.u32(12), selection = e.u32(16), target = e.u32(20);
            x11::Id property = e.u32(24);
            if (property == 0) property = target;   // an old client without a property: use the target
            bool ok = selection == atoms_->clipboard && ownsClipboard_;
            if (ok && target == atoms_->targets) {
                const std::uint32_t list[] = {atoms_->targets, atoms_->utf8, kString};
                conn_.changeProperty(requestor, property, atoms_->atom, 32, std::span<const std::uint8_t>(reinterpret_cast<const std::uint8_t*>(list), sizeof list));
            } else if (ok && (target == atoms_->utf8 || target == kString || target == atoms_->text)) {
                const x11::Id type = target == kString ? kString : atoms_->utf8;
                if (clipboardText_.size() > incrChunk()) {   // too large for one property: announce INCR and send it in pieces
                    const std::uint32_t total = static_cast<std::uint32_t>(std::min<std::size_t>(clipboardText_.size(), 0xFFFFFFFFu));
                    conn_.changeProperty(requestor, property, atoms_->incr, 32, std::span<const std::uint8_t>(reinterpret_cast<const std::uint8_t*>(&total), 4));
                    conn_.changeWindowAttributes(requestor, x11::mask::PropertyChange);
                    std::erase_if(transfers_, [&](const Transfer& t) { return t.requestor == requestor && t.property == property; });
                    transfers_.push_back({requestor, property, type, 0});
                } else conn_.changeProperty(requestor, property, type, 8,
                                            std::span<const std::uint8_t>(reinterpret_cast<const std::uint8_t*>(clipboardText_.data()), clipboardText_.size()));
            } else ok = false;
            std::array<std::uint8_t, 32> n{};
            n[0] = x11::ev::SelectionNotify;
            std::memcpy(&n[4], &lastTime_, 4); std::memcpy(&n[8], &requestor, 4); std::memcpy(&n[12], &selection, 4); std::memcpy(&n[16], &target, 4);
            const x11::Id prop = ok ? property : 0;
            std::memcpy(&n[20], &prop, 4);
            conn_.sendEvent(requestor, false, 0, n);
            break;
        }
        default: break;
    }
}

std::size_t X11Window::incrChunk() const { return std::min<std::size_t>(conn_.maxRequestBytes() > 4096 ? conn_.maxRequestBytes() - 4096 : 1024, 256u << 10); }

void X11Window::dndEnter(const x11::Event& e) {
    dndSource_ = e.u32(12);
    const std::uint32_t flags = e.u32(16);
    dndVersion_ = static_cast<int>(flags >> 24);
    dndUris_ = false;
    if (dndVersion_ > 5) { dndSource_ = 0; return; }
    if (flags & 1) {   // more than three types: they are in the source's XdndTypeList property
        if (const auto p = conn_.getProperty(dndSource_, atoms_->xdndTypeList, kAtomType); p && p->format == 32)
            for (std::size_t i = 0; i + 4 <= p->data.size(); i += 4) { std::uint32_t a; std::memcpy(&a, &p->data[i], 4); if (a == atoms_->uriList) dndUris_ = true; }
    } else {
        for (int i = 0; i < 3; ++i) if (e.u32(20 + static_cast<std::size_t>(i) * 4) == atoms_->uriList) dndUris_ = true;
    }
}

namespace {
// "file:///home/a%20b/x.txt" -> "/home/a b/x.txt"; anything but a local file URI gives an empty string
std::string pathFromUri(std::string_view uri) {
    if (!uri.starts_with("file://")) return {};
    uri.remove_prefix(7);
    const auto slash = uri.find('/');
    if (slash == std::string_view::npos) return {};
    if (slash != 0 && uri.substr(0, slash) != "localhost") return {};   // another machine's file
    uri.remove_prefix(slash);
    std::string out;
    for (std::size_t i = 0; i < uri.size(); ++i) {
        if (uri[i] == '%' && i + 2 < uri.size() + 0 && std::isxdigit(static_cast<unsigned char>(uri[i + 1])) && std::isxdigit(static_cast<unsigned char>(uri[i + 2]))) {
            out.push_back(static_cast<char>(std::stoi(std::string(uri.substr(i + 1, 2)), nullptr, 16)));
            i += 2;
        } else out.push_back(uri[i]);
    }
    return out;
}
}  // namespace

void X11Window::dndDrop(const x11::Event& e) {
    const x11::Id src = e.u32(12);
    const std::uint32_t time = dndVersion_ >= 1 ? e.u32(20) : 0;
    std::vector<std::string> paths;
    if (dndUris_ && src == dndSource_) {
        conn_.convertSelection(win_, atoms_->xdndSelection, atoms_->uriList, atoms_->dndProp, time);
        const auto n = conn_.waitEvent([&](const x11::Event& ev) { return ev.type() == x11::ev::SelectionNotify && ev.u32(8) == win_ && ev.u32(12) == atoms_->xdndSelection; }, 2000);
        if (n && n->u32(20) != 0)
            if (const auto p = conn_.getProperty(win_, atoms_->dndProp, 0, 0, 0x1FFFFFFF, true); p && p->format == 8) {
                std::string text(p->data.begin(), p->data.end());
                std::size_t at = 0;
                while (at < text.size()) {
                    std::size_t end = text.find('\n', at);
                    if (end == std::string::npos) end = text.size();
                    std::string line = text.substr(at, end - at);
                    if (!line.empty() && line.back() == '\r') line.pop_back();
                    at = end + 1;
                    if (line.empty() || line[0] == '#') continue;
                    if (std::string path = pathFromUri(line); !path.empty()) paths.push_back(std::move(path));
                }
            }
    }
    if (dndVersion_ >= 2) conn_.sendClientMessage(src, 0, win_, atoms_->xdndFinished, {win_, paths.empty() ? 0u : 1u, paths.empty() ? 0u : atoms_->xdndActionCopy, 0, 0});
    dndSource_ = 0;
    if (!paths.empty() && cb_.onDropFiles) cb_.onDropFiles(paths);
}

void X11Window::readWmState() {
    maximized_ = fullscreen_ = false;
    const auto p = conn_.getProperty(win_, atoms_->netWmState, kAtomType);
    if (!p || p->format != 32) return;
    bool vert = false, horz = false;
    for (std::size_t i = 0; i + 4 <= p->data.size(); i += 4) {
        std::uint32_t a;
        std::memcpy(&a, &p->data[i], 4);
        if (a == atoms_->maxVert) vert = true; else if (a == atoms_->maxHorz) horz = true; else if (a == atoms_->fullscreen) fullscreen_ = true;
    }
    maximized_ = vert && horz;
}

void X11Window::sendToRoot(x11::Id type, std::array<std::uint32_t, 5> data) { conn_.sendClientMessage(conn_.screen().root, kRootMask, win_, type, data); }

void X11Window::setTitle(std::string_view title) {
    const std::string t(title);
    conn_.changeProperty(win_, atoms_->netWmName, atoms_->utf8, 8, std::span<const std::uint8_t>(reinterpret_cast<const std::uint8_t*>(t.data()), t.size()));
    conn_.changeProperty(win_, kWmName, kString, 8, std::span<const std::uint8_t>(reinterpret_cast<const std::uint8_t*>(t.data()), t.size()));
}

void X11Window::setBlur(bool on) {
    if (!argb_) return;
    const x11::Id prop = conn_.internAtom("_KDE_NET_WM_BLUR_BEHIND_REGION").value_or(0);
    if (!prop) return;
    if (on) conn_.changeProperty(win_, prop, kCardinal, 32, std::span<const std::uint8_t>{});   // an empty region means the whole window
    else conn_.deleteProperty(win_, prop);
}

void X11Window::setIcon(const std::vector<std::uint32_t>& argb, int size) {
    if (size <= 0 || argb.size() < static_cast<std::size_t>(size) * static_cast<std::size_t>(size)) return;
    std::vector<std::uint32_t> data = {static_cast<std::uint32_t>(size), static_cast<std::uint32_t>(size)};
    for (std::size_t i = 0; i < static_cast<std::size_t>(size) * static_cast<std::size_t>(size); ++i) {   // premultiplied -> straight alpha
        const std::uint32_t p = argb[i], a = p >> 24;
        auto un = [&](std::uint32_t c) { return a == 0 ? 0u : std::min(255u, c * 255 / a); };
        data.push_back(a << 24 | un((p >> 16) & 0xFF) << 16 | un((p >> 8) & 0xFF) << 8 | un(p & 0xFF));
    }
    conn_.changeProperty(win_, atoms_->netWmIcon, kCardinal, 32, bytesOf(data));
}

bool X11Window::presentPixels(std::span<const std::uint8_t> rgba, int width, int height, std::span<const IRect> damage) {
    const std::size_t n = static_cast<std::size_t>(width) * static_cast<std::size_t>(height) * 4;
    if (width <= 0 || height <= 0 || rgba.size() < n || !conn_.alive()) return false;
    if (frame_.size() != n || frameW_ != width || frameH_ != height) return presentPixels(rgba, width, height);   // no cached frame of this size: all of it
    for (const IRect& d : damage) {
        const IRect r = d.intersect({0, 0, width, height});
        if (r.empty()) continue;
        for (int y = r.y0; y < r.y1; ++y) {   // bring the cached copy up to date, then send that part
            const std::size_t from = (static_cast<std::size_t>(y) * static_cast<std::size_t>(width) + static_cast<std::size_t>(r.x0)) * 4;
            const std::size_t to = (static_cast<std::size_t>(y) * static_cast<std::size_t>(width) + static_cast<std::size_t>(r.x1)) * 4;
            for (std::size_t i = from; i < to; i += 4) {
                frame_[i] = rgba[i + 2]; frame_[i + 1] = rgba[i + 1]; frame_[i + 2] = rgba[i]; frame_[i + 3] = argb_ ? rgba[i + 3] : 0;
            }
        }
        repaint(r.x0, r.y0, r.width(), r.height());
    }
    return conn_.alive();
}

bool X11Window::presentPixels(std::span<const std::uint8_t> rgba, int width, int height) {
    if (width <= 0 || height <= 0 || rgba.size() < static_cast<std::size_t>(width) * static_cast<std::size_t>(height) * 4 || !conn_.alive()) return false;
    const std::size_t n = static_cast<std::size_t>(width) * static_cast<std::size_t>(height) * 4;
    frame_.resize(n);
    for (std::size_t i = 0; i < n; i += 4) {   // RGBA -> the server's BGRX
        frame_[i] = rgba[i + 2]; frame_[i + 1] = rgba[i + 1]; frame_[i + 2] = rgba[i]; frame_[i + 3] = argb_ ? rgba[i + 3] : 0;   // (premultiplied, as compositors expect)
    }
    frameW_ = width; frameH_ = height;
    conn_.putImageRows(win_, gc_, static_cast<std::uint16_t>(width), depth_, static_cast<std::size_t>(width) * 4, static_cast<std::uint16_t>(height), frame_);
    return conn_.alive();
}

// Answers an Expose: the part of the last frame that was uncovered goes back on the window (X11 does not keep the window's pixels).
void X11Window::repaint(int x, int y, int w, int h) {
    if (frame_.empty() || frameW_ <= 0) return;
    x = std::clamp(x, 0, frameW_); y = std::clamp(y, 0, frameH_);
    w = std::min(w, frameW_ - x); h = std::min(h, frameH_ - y);
    if (w <= 0 || h <= 0) return;
    std::vector<std::uint8_t> part(static_cast<std::size_t>(w) * static_cast<std::size_t>(h) * 4);
    for (int row = 0; row < h; ++row)
        std::memcpy(&part[static_cast<std::size_t>(row) * static_cast<std::size_t>(w) * 4], &frame_[(static_cast<std::size_t>(y + row) * static_cast<std::size_t>(frameW_) + static_cast<std::size_t>(x)) * 4], static_cast<std::size_t>(w) * 4);
    const std::size_t rowBytes = static_cast<std::size_t>(w) * 4;
    const std::size_t perStrip = std::max<std::size_t>(1, (conn_.maxRequestBytes() - 64) / rowBytes);
    for (int r = 0; r < h; r += static_cast<int>(perStrip)) {
        const int rows = static_cast<int>(std::min<std::size_t>(perStrip, static_cast<std::size_t>(h - r)));
        conn_.putImage(win_, gc_, static_cast<std::uint16_t>(w), static_cast<std::uint16_t>(rows), static_cast<std::int16_t>(x), static_cast<std::int16_t>(y + r), depth_,
                       std::span<const std::uint8_t>(part).subspan(static_cast<std::size_t>(r) * rowBytes, static_cast<std::size_t>(rows) * rowBytes));
    }
}

void X11Window::startMove() {
    if (const auto p = conn_.queryPointer(conn_.screen().root)) sendToRoot(atoms_->moveResize, {static_cast<std::uint32_t>(static_cast<std::int32_t>(p->rootX)), static_cast<std::uint32_t>(static_cast<std::int32_t>(p->rootY)), 8, 1, 1});
}

void X11Window::startResize(Edge e) {
    int dir = -1;
    switch (e) {
        case Edge::TopLeft: dir = 0; break; case Edge::Top: dir = 1; break; case Edge::TopRight: dir = 2; break; case Edge::Right: dir = 3; break;
        case Edge::BottomRight: dir = 4; break; case Edge::Bottom: dir = 5; break; case Edge::BottomLeft: dir = 6; break; case Edge::Left: dir = 7; break;
        default: return;
    }
    if (const auto p = conn_.queryPointer(conn_.screen().root)) sendToRoot(atoms_->moveResize, {static_cast<std::uint32_t>(static_cast<std::int32_t>(p->rootX)), static_cast<std::uint32_t>(static_cast<std::int32_t>(p->rootY)), static_cast<std::uint32_t>(dir), 1, 1});
}

void X11Window::setMaximized() { sendToRoot(atoms_->netWmState, {1, atoms_->maxVert, atoms_->maxHorz, 1, 0}); }
void X11Window::toggleMaximize() { sendToRoot(atoms_->netWmState, {maximized_ ? 0u : 1u, atoms_->maxVert, atoms_->maxHorz, 1, 0}); }
void X11Window::toggleFullscreen() { sendToRoot(atoms_->netWmState, {fullscreen_ ? 0u : 1u, atoms_->fullscreen, 0, 1, 0}); }
void X11Window::minimize() { sendToRoot(atoms_->changeState, {3, 0, 0, 0, 0}); }   // IconicState

void X11Window::setCursor(Cursor c) {
    if (c == cursor_ && cursors_[static_cast<std::size_t>(c)]) return;
    cursor_ = c;
    static constexpr std::uint16_t glyphs[] = {68, 152, 60, 138, 16, 70, 96, 134, 136, 12, 14};   // left_ptr, xterm, hand2, the sides and the corners
    x11::Id& id = cursors_[static_cast<std::size_t>(c)];
    if (!id) { id = conn_.newId(); conn_.createGlyphCursor(id, fontCursor_, glyphs[static_cast<std::size_t>(c)], static_cast<std::uint16_t>(glyphs[static_cast<std::size_t>(c)] + 1)); }
    conn_.defineCursor(win_, id);
}

void X11Window::setClipboard(std::string text) {
    clipboardText_ = std::move(text);
    ownsClipboard_ = true;
    conn_.setSelectionOwner(atoms_->clipboard, win_, lastTime_);
}

std::string X11Window::clipboard() {
    if (ownsClipboard_) return clipboardText_;
    const auto owner = conn_.selectionOwner(atoms_->clipboard);
    if (!owner || *owner == 0) return {};
    conn_.convertSelection(win_, atoms_->clipboard, atoms_->utf8, atoms_->selProp, lastTime_);
    // wait for the answer (at most 2 s, like the Wayland side); other events stay queued for the next dispatch()
    const auto reply = conn_.waitEvent([&](const x11::Event& e) { return e.type() == x11::ev::SelectionNotify && e.u32(8) == win_ && e.u32(12) == atoms_->clipboard; }, 2000);
    if (!reply || reply->u32(20) == 0) return {};
    const auto p = conn_.getProperty(win_, atoms_->selProp, 0, 0, 0x1FFFFFFF, true);
    if (!p) return {};
    if (p->type == atoms_->incr) {   // a large selection arrives in pieces: each new value of the property is the next one, an empty one is the end
        // the announcing value (written before we deleted it) has its own notification still queued: it is not the first piece
        auto newValue = [&](const x11::Event& e) { return e.type() == x11::ev::PropertyNotify && e.u32(4) == win_ && e.u32(8) == atoms_->selProp && e.u8(16) == 0; };
        while (conn_.waitEvent(newValue, 0)) {}
        std::string out;
        constexpr std::size_t kMax = 256u << 20;   // enough for any text; more is cut off rather than exhausting memory
        for (;;) {
            const auto n = conn_.waitEvent(newValue, 2000);
            if (!n) return {};   // the owner stopped answering
            const auto c = conn_.getProperty(win_, atoms_->selProp, 0, 0, 0x1FFFFFFF, true);
            if (!c || c->format != 8) return {};
            if (c->data.empty()) break;
            out.append(c->data.begin(), c->data.end());
            if (out.size() > kMax) break;
        }
        return out;
    }
    if (p->format != 8) return {};
    return std::string(p->data.begin(), p->data.end());
}

}  // namespace darksister
