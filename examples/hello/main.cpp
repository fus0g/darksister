// SPDX-License-Identifier: MIT
// hello - the smallest useful darksister program: a window, a few shapes and some text, and a text field you can type into.
//
//   ./hello                      opens the window (Esc closes it)
//   ./hello --screenshot out.png renders one frame to a PNG and exits
//   ./hello --soft out.png       the same frame, drawn on the CPU: no window and no GPU needed
//   ./hello --scale 1.5          pretends the screen is at 150% (needs wp_viewporter)
//   ./hello --x11                opens the window on an X11 display (CPU rendering); the default is Wayland, then X11
//   ./hello --software           opens the window but draws it on the CPU (this also happens by itself when Vulkan is unusable)
//
// It imports only darksister: no other part of any application.
import std;
import darksister.draw;
import darksister.font;
import darksister.geometry;
import darksister.icons;
import darksister.input;
import darksister.lineedit;
import darksister.path;
import darksister.raster;
import darksister.util;
import darksister.vulkan;
import darksister.wayland;

using namespace darksister;

namespace {

constexpr Color kBackground = Color::rgb(0x0b0c10);
constexpr Color kCard = Color::rgb(0x15171d);
constexpr Color kText = Color::rgb(0xd6d9e0);
constexpr Color kDim = Color::rgb(0x8a8e98);
constexpr Color kAccent = Color::rgb(0x5aa7ff);

// Everything on screen, in logical pixels; the renderer works in physical ones, so each length is multiplied by `s`.
void draw(DrawList& dl, FontAtlas& font, float s, float width, float height, const LineEdit& field, bool caretOn) {
    dl.clear();
    const float pad = 32 * s;
    const Rect card{pad, pad, width - 2 * pad, height - 2 * pad};
    dl.rect(font, card.x, card.y, card.w, card.h, kCard, 14 * s);
    dl.ring(font, card.x, card.y, card.w, card.h, Color::rgb(0xffffff, 34), 14 * s, std::max(1.0f, std::round(s)));

    float x = card.x + 28 * s, y = card.y + 24 * s;
    Icons::glyph(dl, font, x, y + 2 * s, static_cast<int>(std::round(26 * s)), mdi::Cog, kAccent);
    dl.titleText(font, x + 40 * s, y, "darksister", kText);
    y += font.uiLineHeight() * 1.85f + 12 * s;
    dl.uiText(font, x, y, "A Wayland window and a Vulkan renderer as C++23 modules.", kDim);
    y += font.uiLineHeight() + 28 * s;

    dl.uiText(font, x, y, "Type here", kDim);
    y += font.uiLineHeight() + 8 * s;
    const Rect in{x, y, card.w - 56 * s, std::round(38 * s)};
    dl.rect(font, in.x, in.y, in.w, in.h, Color::rgb(0xffffff, 34), 8 * s);
    dl.rect(font, in.x + 1, in.y + 1, in.w - 2, in.h - 2, Color::rgb(0x0b0c10), 7 * s);
    const float tx = in.x + 12 * s, ty = in.y + (in.h - font.uiLineHeight()) / 2;
    dl.uiText(font, tx, ty, field.text, kText);
    if (caretOn) {
        const float cx = tx + font.uiWidth(std::string_view(field.text).substr(0, field.cur));
        dl.rect(font, std::round(cx), ty, std::max(2.0f, std::round(1.5f * s)), font.uiLineHeight(), kAccent);
    }

    y = in.bottom() + 28 * s;
    dl.uiText(font, x, y, "English, \xD7\xA2\xD7\x91\xD7\xA8\xD7\x99\xD7\xAA, \xD8\xA7\xD9\x84\xD8\xB9\xD8\xB1\xD8\xA8\xD9\x8A\xD8\xA9, \xE0\xA4\xB9\xE0\xA4\xBF\xE0\xA4\xA8\xE0\xA5\x8D\xE0\xA4\xA6\xE0\xA5\x80, \xE6\x97\xA5\xE6\x9C\xAC\xE8\xAA\x9E: one line of text", kText);
    y += font.uiLineHeight() + 10 * s;
    dl.text(font, x, y, "auto answer = 6 * 7;   // text on the code grid", Color::rgb(0x7fc97f));
    dl.text(font, x, y + font.lineHeight() + 4 * s, "Esc closes the window", kDim);

    // Vector paths: filled and stroked shapes, anti-aliased, cached as masks. Coordinates are in physical pixels, like everything here.
    const float py = y + font.lineHeight() * 2 + 18 * s;
    Path star;
    for (int i = 0; i < 10; ++i) {
        const float a = static_cast<float>(i) * 0.6283185f - 1.5707963f, r = (i % 2 == 0 ? 34.0f : 14.0f) * s;
        if (i == 0) star.moveTo(std::cos(a) * r, std::sin(a) * r); else star.lineTo(std::cos(a) * r, std::sin(a) * r);
    }
    star.close();
    dl.fillPath(font, x + 40 * s, py + 38 * s, star, kAccent);
    Path wave;
    wave.moveTo(0, 0);
    for (int i = 0; i < 4; ++i) wave.cubicTo((i * 50 + 15) * s, -36 * s, (i * 50 + 35) * s, 36 * s, (i + 1) * 50 * s, 0);
    StrokeStyle line;
    line.width = 5 * s;
    line.cap = LineCap::Round;
    line.join = LineJoin::Round;
    dl.strokePath(font, x + 110 * s, py + 38 * s, wave, line, Color::rgb(0x7fc97f));
    Path ring;
    ring.ellipse(0, 0, 34 * s, 34 * s).ellipse(0, 0, 20 * s, 20 * s);
    dl.fillPath(font, x + 380 * s, py + 38 * s, ring, Color::rgb(0xe6a23c), FillRule::EvenOdd);
    Path heart;
    heart.moveTo(0, 12 * s).cubicTo(-38 * s, -14 * s, -14 * s, -40 * s, 0, -16 * s).cubicTo(14 * s, -40 * s, 38 * s, -14 * s, 0, 12 * s).close();
    StrokeStyle outline;
    outline.width = 3 * s;
    outline.join = LineJoin::Round;
    dl.strokePath(font, x + 470 * s, py + 40 * s, heart, outline, Color::rgb(0xe0454d));
    Path tag;
    tag.roundRect(0, 0, 120 * s, 40 * s, 20 * s);
    dl.fillPath(font, x + 540 * s, py + 18 * s, tag, Color::rgb(0xffffff, 28));
    dl.strokePath(font, x + 540 * s, py + 18 * s, tag, StrokeStyle{.width = 1.5f * s}, Color::rgb(0xffffff, 90));
}

}  // namespace

int main(int argc, char** argv) {
    std::string screenshot, soft;
    bool forceSoftware = false;
    float forceScale = 0;
    WindowBackend backend = WindowBackend::Auto;
    for (int i = 1; i < argc; ++i) {
        if (std::string_view(argv[i]) == "--software") forceSoftware = true;
        if (std::string_view(argv[i]) == "--x11") backend = WindowBackend::X11;
        if (std::string_view(argv[i]) == "--scale" && i + 1 < argc) forceScale = std::stof(argv[++i]);
        if (std::string_view(argv[i]) == "--screenshot" && i + 1 < argc) screenshot = argv[++i];
        if (std::string_view(argv[i]) == "--soft" && i + 1 < argc) soft = argv[++i];
    }

    FontAtlas font;
    if (auto r = font.load(); !r) { std::println(std::cerr, "hello: {}", r.error()); return 1; }

    if (!soft.empty()) {   // headless: draw the frame with the CPU renderer and write it as a PNG
        LineEdit field;
        field.set("Hello, Wayland");
        font.setSizes(15.0f, 14.0f);
        DrawList dl;
        draw(dl, font, 1.0f, 900, 560, field, true);
        SoftRenderer sr;
        std::vector<std::uint8_t> px;
        sr.render(dl, font, kBackground, false, 900, 560, px);
        if (!writePng(soft, 900, 560, px)) { std::println(std::cerr, "hello: cannot write {}", soft); return 1; }
        std::println("software frame written to {}", soft);
        return 0;
    }

    Window win;
    LineEdit field;
    field.set("Hello, Wayland");
    bool running = true, dirty = true;
    float scale = 1;
    float width = 900, height = 560;

    win.onResize = [&](int w, int h, float s) {
        width = static_cast<float>(w);
        height = static_cast<float>(h);
        if (s != scale) { scale = s; font.setSizes(15.0f * s, 14.0f * s); }
        dirty = true;
    };
    win.onKey = [&](const KeyEvent& k) {
        if (k.key == Key::Escape) { running = false; return; }
        // key() does the editing itself, typed characters included; it returns false for keys it has no use for.
        field.key(k, [&] { return win.clipboard(); }, [&](const std::string& t) { win.setClipboard(t); });
        dirty = true;
    };
    win.onClose = [&] { running = false; };

    if (auto r = win.create("darksister - hello", 900, 560, {.backend = backend, .appId = "darksister-hello", .forceScale = forceScale}); !r) {
        std::println(std::cerr, "hello: {}", r.error());
        return 1;
    }
    scale = win.scale();
    width = static_cast<float>(win.width());
    height = static_cast<float>(win.height());
    font.setSizes(15.0f * scale, 14.0f * scale);

    Renderer ren;
    RendererConfig rc;
    if (forceSoftware) rc.software = SoftwareMode::Always;
    ren.configure(rc);
    // Where a CPU-rendered frame goes. Always set it: then the renderer falls back by itself when Vulkan cannot start.
    ren.setSoftwarePresenter([&](std::span<const std::uint8_t> px, int w, int h, std::span<const IRect> damage) { return win.presentPixels(px, w, h, damage); }, win.supportsAlpha());
    if (auto r = win.usingX11() ? ren.initX11(win.x11WindowId()) : ren.init(win.display(), win.surface()); !r) { std::println(std::cerr, "hello: {}", r.error()); return 1; }
    ren.setExtent(static_cast<std::uint32_t>(physical(win.width(), scale)), static_cast<std::uint32_t>(physical(win.height(), scale)));
    std::println("Vulkan device: {}   scale: {}x", ren.deviceName(), scale);

    DrawList dl;
    bool shotRequested = false;
    int frames = 0;
    auto lastBlink = std::chrono::steady_clock::now();
    bool caretOn = true;
    while (running && win.pump(dirty ? 0 : 250)) {
        const auto now = std::chrono::steady_clock::now();
        if (screenshot.empty() && now - lastBlink > std::chrono::milliseconds(530)) { caretOn = !caretOn; lastBlink = now; dirty = true; }
        if (!dirty || !win.configured()) continue;
        const int pw = physical(static_cast<int>(width), scale), ph = physical(static_cast<int>(height), scale);
        ren.setExtent(static_cast<std::uint32_t>(pw), static_cast<std::uint32_t>(ph));
        draw(dl, font, scale, static_cast<float>(pw), static_cast<float>(ph), field, caretOn);
        if (ren.render(dl, font, kBackground) == RenderStatus::Presented) ++frames;
        if (screenshot.empty()) { dirty = false; continue; }
        // Screenshot mode: let a few frames settle, ask for one capture, and leave when it has been written.
        if (frames >= 3 && !shotRequested) { shotRequested = true; ren.requestScreenshot(screenshot); }
        else if (shotRequested && ren.screenshotDone()) running = false;
    }
    return 0;
}
