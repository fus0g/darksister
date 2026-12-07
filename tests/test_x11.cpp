// SPDX-License-Identifier: MIT
// Tests for darksister.x11 against a real X server (the one named by $DISPLAY). Windows are created but never mapped, so nothing appears on
// screen. They are skipped when there is no X server to talk to.
#include <poll.h>
import std;
import darksister.input;
import darksister.x11;
import darksister.x11window;
#include "check.hpp"

using namespace darksister::x11;
using darksister::X11Window;
using darksister::WindowCallbacks;

void runX11Tests() {
    auto opened = Connection::open();
    if (!opened) { std::println("x11 tests skipped: {}", opened.error()); return; }
    Connection& c = *opened;
    const Screen& sc = c.screen();
    {   // the setup reply
        CHECK(sc.root != 0 && sc.widthPx > 0 && sc.heightPx > 0 && !sc.depths.empty());
        CHECK(sc.rootDepth == 24 || sc.rootDepth == 32 || sc.rootDepth == 30);
        CHECK(!c.setup().vendor.empty() && !c.setup().formats.empty() && c.setup().screens.size() >= 1);
        CHECK(std::ranges::any_of(sc.depths, [&](const Depth& d) { return std::ranges::any_of(d.visuals, [&](const Visual& v) { return v.id == sc.rootVisual && v.cls == 4; }); }));   // the root visual is TrueColor
        CHECK(c.bigRequests() && c.maxRequestBytes() > 262140);
    }
    {   // atoms: predefined ones have fixed numbers, new ones are stable
        CHECK(c.internAtom("WM_NAME").value_or(0) == 39 && c.internAtom("STRING").value_or(0) == 31);
        const Id a = c.internAtom("DARKSISTER_TEST_ATOM").value_or(0);
        CHECK(a > 68 && c.internAtom("DARKSISTER_TEST_ATOM").value_or(1) == a);
        CHECK(c.atomName(a).value_or("") == "DARKSISTER_TEST_ATOM");
        CHECK(c.internAtom("DARKSISTER_NO_SUCH_ATOM_EVER", true).value_or(1) == 0);   // only-if-exists: none
    }
    const Id win = c.newId();
    WindowParams wp;
    wp.width = 64; wp.height = 48;
    wp.eventMask = mask::PropertyChange | mask::StructureNotify;
    c.createWindow(win, wp);
    {   // geometry and a property written and read back
        const auto g = c.getGeometry(win);
        CHECK(g && g->width == 64 && g->height == 48);
        const Id prop = c.internAtom("DARKSISTER_PROP").value_or(0), utf8 = c.internAtom("UTF8_STRING").value_or(0);
        const std::string text = "h\xC3\xA9llo \xE2\x82\xAC";
        c.changeProperty(win, prop, utf8, 8, std::span<const std::uint8_t>(reinterpret_cast<const std::uint8_t*>(text.data()), text.size()));
        const auto p = c.getProperty(win, prop);
        CHECK(p && p->type == utf8 && p->format == 8 && std::string(p->data.begin(), p->data.end()) == text);
        const std::vector<std::uint32_t> words = {1, 2, 0xDEADBEEF, 4};
        c.changeProperty(win, prop, 6 /*CARDINAL*/, 32, std::span<const std::uint8_t>(reinterpret_cast<const std::uint8_t*>(words.data()), words.size() * 4));
        const auto q = c.getProperty(win, prop);
        CHECK(q && q->format == 32 && q->data.size() == 16 && std::memcmp(q->data.data(), words.data(), 16) == 0);
        c.deleteProperty(win, prop);
        CHECK(c.getProperty(win, prop).value().data.empty());
        // a property of 1 MB goes through BIG-REQUESTS (and the server's replies are read while we write)
        std::vector<std::uint32_t> big(256 * 1024);
        for (std::size_t i = 0; i < big.size(); ++i) big[i] = static_cast<std::uint32_t>(i * 2654435761u);
        c.changeProperty(win, prop, 6, 32, std::span<const std::uint8_t>(reinterpret_cast<const std::uint8_t*>(big.data()), big.size() * 4));
        const auto r = c.getProperty(win, prop);
        CHECK(r && r->data.size() == big.size() * 4 && std::memcmp(r->data.data(), big.data(), r->data.size()) == 0);
        c.deleteProperty(win, prop);
    }
    {   // pixels: put an image into a pixmap (in strips) and read it back
        const std::uint8_t depth = sc.rootDepth == 30 ? 24 : sc.rootDepth;
        const auto fmt = std::ranges::find_if(c.setup().formats, [&](const PixmapFormat& f) { return f.depth == depth; });
        CHECK(fmt != c.setup().formats.end() && fmt->bitsPerPixel == 32);
        if (fmt != c.setup().formats.end() && fmt->bitsPerPixel == 32) {
            const std::uint16_t w = 320, h = 200;   // 256 KB of pixels: more than one strip at 64 KB per request
            const Id pm = c.newId(), gc = c.newId();
            c.createPixmap(pm, win, depth, w, h);
            c.createGC(gc, pm);
            std::vector<std::uint8_t> px(static_cast<std::size_t>(w) * h * 4);
            for (int y = 0; y < h; ++y)
                for (int x = 0; x < w; ++x) { std::uint8_t* p = &px[(static_cast<std::size_t>(y) * w + static_cast<std::size_t>(x)) * 4]; p[0] = static_cast<std::uint8_t>(x); p[1] = static_cast<std::uint8_t>(y); p[2] = static_cast<std::uint8_t>(x ^ y); p[3] = 0; }
            c.putImageRows(pm, gc, w, depth, static_cast<std::size_t>(w) * 4, h, px);
            const auto back = c.getImage(pm, 0, 0, w, h);
            CHECK(back && back->size() == px.size());
            bool same = back && back->size() == px.size();
            for (std::size_t i = 0; same && i < px.size(); i += 4) same = (*back)[i] == px[i] && (*back)[i + 1] == px[i + 1] && (*back)[i + 2] == px[i + 2];   // the 4th byte is unused padding
            CHECK(same);
            c.freeGC(gc);
            c.freePixmap(pm);
        }
    }
    {   // events: a client message to our own window comes back as an event
        const Id type = c.internAtom("DARKSISTER_MSG").value_or(0);
        c.sendClientMessage(win, 0, win, type, {11, 22, 33, 44, 55});
        bool got = false;
        for (int i = 0; i < 20 && !got; ++i) {
            const auto e = c.nextEvent(500);
            if (!e) break;
            if (e->type() == ev::ClientMessage && e->u32(8) == type) { got = e->u32(12) == 11 && e->u32(28) == 55 && e->synthetic(); }
        }
        CHECK(got);
        CHECK(!c.nextEvent(0).has_value());
    }
    {   // errors are reported, not fatal: an unknown window
        const auto g = c.getGeometry(0x7FFFFFF);
        CHECK(!g && g.error().find("Drawable") != std::string::npos);
        CHECK(c.alive());
    }
    {   // the keyboard and modifier maps
        const auto km = c.keyboardMapping();
        CHECK(km && km->perKeycode >= 2 && !km->keysyms.empty());
        if (km) {
            const std::size_t a = (38 - km->first) * km->perKeycode;   // keycode 38 is "a" on a PC keyboard
            CHECK(a + 1 < km->keysyms.size() && (km->keysyms[a] == 'a' || km->keysyms[a] > 0) );
        }
        const auto mm = c.modifierMapping();
        CHECK(mm && mm->size() >= 8);
    }
    {   // the pointer and the selection owner can be asked
        CHECK(c.queryPointer(sc.root).has_value());
        CHECK(c.selectionOwner(c.internAtom("CLIPBOARD").value_or(0)).has_value());
        const auto ext = c.queryExtension("MIT-SHM");
        CHECK(ext.has_value());
    }
    c.destroyWindow(win);
    CHECK(c.getGeometry(win).has_value() == false);   // gone
    CHECK(c.alive());
    {   // a refused display
        const auto bad = Connection::open(":9999");
        CHECK(!bad);
        CHECK(!Connection::open("somehost:0") && !Connection::open("nonsense"));
    }

    // The window itself. This maps a real window for a moment, so it runs only when DARKSISTER_TEST_WINDOWS=1 (CI sets it).
    if (const char* run = std::getenv("DARKSISTER_TEST_WINDOWS"); run && *run == '1') {
        WindowCallbacks cb;
        int resizes = 0;
        cb.onResize = [&](int, int, float) { ++resizes; };
        auto w = X11Window::open(cb, "darksister test \xE2\x82\xAC", 500, 340, "darksister-test", 1.0f);
        CHECK(w.has_value());
        if (w) {
            X11Window& win = **w;
            // the window manager and a compositing server need a moment before a new window shows what is drawn on it (X11 gives no
            // notice); a program that draws earlier gets its frame back from the cached copy when the Expose arrives
            for (int i = 0; i < 12; ++i) { pollfd pf{win.fd(), POLLIN, 0}; ::poll(&pf, 1, 50); win.dispatch(); }
            CHECK(win.configured() && win.scale() == 1.0f && win.width() > 0 && win.height() > 0);
            Connection& ob = c;   // look at the window from another connection
            const auto title = ob.getProperty(win.windowId(), ob.internAtom("_NET_WM_NAME").value_or(0));
            CHECK(title && std::string(title->data.begin(), title->data.end()) == "darksister test \xE2\x82\xAC");
            const auto cls = ob.getProperty(win.windowId(), 67);   // WM_CLASS
            CHECK(cls && std::string(cls->data.begin(), cls->data.end()).starts_with("darksister-test"));
            // a frame goes to the screen as it was drawn: put one on the window and read the window's own pixels back
            const int fw = win.width(), fh = win.height();
            std::vector<std::uint8_t> rgba(static_cast<std::size_t>(fw) * static_cast<std::size_t>(fh) * 4);
            for (int y = 0; y < fh; ++y)
                for (int x = 0; x < fw; ++x) { std::uint8_t* p = &rgba[(static_cast<std::size_t>(y) * static_cast<std::size_t>(fw) + static_cast<std::size_t>(x)) * 4]; p[0] = static_cast<std::uint8_t>(x * 255 / fw); p[1] = static_cast<std::uint8_t>(y * 255 / fh); p[2] = 77; p[3] = 255; }
            CHECK(win.presentPixels(rgba, fw, fh));
            // (GetImage of a window needs it fully visible and unobscured; copying into a pixmap first has no such condition)
            const Id pm = ob.newId(), pgc = ob.newId();
            ob.createPixmap(pm, win.windowId(), 24, static_cast<std::uint16_t>(fw), static_cast<std::uint16_t>(fh));
            ob.createGC(pgc, pm);
            ob.copyArea(win.windowId(), pm, pgc, 0, 0, 0, 0, static_cast<std::uint16_t>(fw), static_cast<std::uint16_t>(fh));
            const auto back = ob.getImage(pm, 0, 0, static_cast<std::uint16_t>(fw), static_cast<std::uint16_t>(fh));
            ob.freeGC(pgc);
            ob.freePixmap(pm);
            bool same = back && back->size() == rgba.size();
            for (std::size_t i = 0; same && i < rgba.size(); i += 4) same = (*back)[i] == rgba[i + 2] && (*back)[i + 1] == rgba[i + 1] && (*back)[i + 2] == rgba[i];   // BGRX on the server
            if (!same) {
                if (!back) std::println(std::cerr, "GetImage: {}", back.error());
                std::size_t bad = 0, first = 0, n = 0;
                for (std::size_t i = 0; back && i < std::min(back->size(), rgba.size()); i += 4)
                    if ((*back)[i] != rgba[i + 2] || (*back)[i + 1] != rgba[i + 1] || (*back)[i + 2] != rgba[i]) { if (!n++) first = i; ++bad; }
                std::println(std::cerr, "readback: {} of {} pixels differ ({}x{} window; first at pixel {}: got {},{},{} wanted {},{},{}); got {} bytes, wanted {}",
                             bad, rgba.size() / 4, fw, fh, first / 4, back ? (*back)[first] : 0, back ? (*back)[first + 1] : 0, back ? (*back)[first + 2] : 0, rgba[first + 2], rgba[first + 1], rgba[first], back ? back->size() : 0, rgba.size());
            }
            CHECK(same);
            // a program that draws at once, before the window is ready, still ends up with its picture: the cached frame answers the Expose
            if (auto early = X11Window::open(cb, "darksister test early", 500, 340, "darksister-test", 1.0f)) {
                X11Window& ew = **early;
                const int ew_ = ew.width(), eh = ew.height();
                std::vector<std::uint8_t> frame(static_cast<std::size_t>(ew_) * static_cast<std::size_t>(eh) * 4);
                for (std::size_t i = 0; i < frame.size(); i += 4) { frame[i] = 200; frame[i + 1] = 100; frame[i + 2] = 50; frame[i + 3] = 255; }
                CHECK(ew.presentPixels(frame, ew_, eh));
                for (int i = 0; i < 20; ++i) { pollfd pf{ew.fd(), POLLIN, 0}; ::poll(&pf, 1, 50); ew.dispatch(); }
                const Id pm = ob.newId(), pgc = ob.newId();
                ob.createPixmap(pm, ew.windowId(), 24, 8, 8);
                ob.createGC(pgc, pm);
                ob.copyArea(ew.windowId(), pm, pgc, 3, 3, 0, 0, 8, 8);
                const auto px = ob.getImage(pm, 0, 0, 8, 8);
                CHECK(px && (*px)[0] == 50 && (*px)[1] == 100 && (*px)[2] == 200);   // BGRX: the colour of the frame, not black
            }
            // the clipboard between two windows: one owns the text, the other asks for it while the owner answers on its own thread
            auto w2 = X11Window::open(cb, "darksister test 2", 120, 80, "darksister-test", 1.0f);
            CHECK(w2.has_value());
            if (w2) {
                const std::string text = "clipboard \xE2\x82\xAC " + std::string(300000, 'x');   // 300 KB: needs BIG-REQUESTS, but no INCR
                win.setClipboard(text);
                std::atomic<bool> stop{false};
                std::thread owner([&] {
                    while (!stop) { pollfd pf{win.fd(), POLLIN, 0}; ::poll(&pf, 1, 20); win.dispatch(); }
                });
                const std::string got = (*w2)->clipboard();
                stop = true;
                owner.join();
                CHECK(got == text);
                CHECK(!got.empty());
            }
        }
    }
}
