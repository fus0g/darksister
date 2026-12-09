// SPDX-License-Identifier: MIT
// edit - a small code editor made only of darksister parts: a file tree, tabs, the code view with its minimap, caret animation and
// mouse selection, a status row and a go-to-line prompt. It is the skeleton to start another IDE from.
//
//   ./edit [folder-or-file ...]         Esc leaves a prompt; Ctrl+S saves, Ctrl+W closes a tab, Ctrl+G goes to a line,
//                                        Ctrl+B shows / hides the tree, Ctrl+Q quits
//   ./edit --soft out.png [file ...]    draws one frame on the CPU (no window, no GPU) and writes it as a PNG
#include <cstdlib>
import std;
import darksister.codeview;
import darksister.controls;
import darksister.draw;
import darksister.filetree;
import darksister.font;
import darksister.geometry;
import darksister.icons;
import darksister.input;
import darksister.lineedit;
import darksister.raster;
import darksister.textbuffer;
import darksister.textdocument;
import darksister.util;
import darksister.vulkan;
import darksister.wayland;
import darksister.widgets;

using namespace darksister;
namespace fs = std::filesystem;

namespace {

constexpr Color kBackground = Color::rgb(0x0b0c10);
constexpr Color kPanel = Color::rgb(0x0e0f12);

struct Editor {
    std::vector<std::unique_ptr<TextDocument>> docs;
    int cur = -1;
    FileTree tree;
    ui::TabBar bar;
    ui::TreeView treeView;
    ui::Minimap mini;
    ui::CaretAnimator caret;
    ui::ClickCounter clicks;
    LineEdit prompt;
    bool promptOpen = false, sidebar = true, dragging = false, miniDrag = false, caretOn = true;
    float treeScroll = 0, mx = 0, my = 0, scale = 1, width = 900, height = 560;
    int hoverTab = -1;
    std::string message;
    ui::Theme theme;
    ui::CodeStyle code;

    // ---- geometry (physical pixels)
    float sideW() const { return sidebar ? std::round(260 * scale) : 0; }
    float tabH() const { return std::round(34 * scale); }
    float statusH() const { return std::round(26 * scale); }
    float promptH() const { return promptOpen ? std::round(32 * scale) : 0; }
    Rect tabsR() const { return {sideW(), 0, width - sideW(), tabH()}; }
    Rect editorR() const { return {sideW(), tabH(), width - sideW(), height - tabH() - statusH() - promptH()}; }
    Rect treeR() const { return {0, 0, sideW(), height - statusH()}; }
    Rect listR() const { return {0, std::round(40 * scale), sideW(), height - statusH() - std::round(40 * scale)}; }
    Rect miniR() const { const Rect e = editorR(); const float w = e.w > 640 * scale ? std::round(92 * scale) : 0; return {e.right() - w, e.y, w, e.h}; }

    TextDocument* doc() { return cur >= 0 && cur < static_cast<int>(docs.size()) ? docs[static_cast<std::size_t>(cur)].get() : nullptr; }
    float gutterW(const TextDocument& d, FontAtlas& f) const { return (static_cast<float>(std::max<std::size_t>(3, std::to_string(d.buf.lineCount()).size())) + 3.4f) * f.cellW(); }
    float maxScroll(const TextDocument& d, FontAtlas& f) const { return std::max(0.0f, static_cast<float>(d.buf.lineCount()) * f.lineHeight() - editorR().h * 0.5f); }

    void open(const fs::path& file) {
        for (std::size_t i = 0; i < docs.size(); ++i)
            if (docs[i]->path == fs::absolute(file).lexically_normal().string()) { cur = static_cast<int>(i); return; }
        auto text = readFile(file);
        if (!text) { message = "cannot read " + file.string(); return; }
        auto d = std::make_unique<TextDocument>();
        d->buf.setText(*text);
        d->setPath(file.string());
        d->buf.markSaved();
        docs.push_back(std::move(d));
        cur = static_cast<int>(docs.size()) - 1;
    }
    void closeTab(int i) {
        if (i < 0 || i >= static_cast<int>(docs.size())) return;
        docs.erase(docs.begin() + i);
        cur = docs.empty() ? -1 : std::min(cur, static_cast<int>(docs.size()) - 1);
    }
    void save() {
        TextDocument* d = doc();
        if (!d || d->path.empty()) return;
        if (writeFileAtomic(d->path, d->buf.text())) { d->buf.markSaved(); message = "saved " + d->name; }
        else message = "cannot save " + d->name;
    }

    // ---- drawing
    void layoutTabs(bool snap) {
        std::vector<ui::TabBar::Item> items;
        for (auto& d : docs) items.push_back({d.get(), d->name});
        bar.sync(items, [&](const std::string& n) { return std::clamp(110.0f * scale + static_cast<float>(n.size()) * 7 * scale, 120 * scale, 260 * scale); }, snap);
        bar.layout(tabsR(), scale, doc(), snap);
    }

    void draw(DrawList& dl, FontAtlas& font) {
        dl.clear();
        ui::Painter p{dl, font, scale, theme};
        const float s = scale;
        layoutTabs(true);
        TextDocument* d = doc();
        const Rect er = editorR();
        if (d) {
            d->scrollY = d->targetY = std::clamp(d->targetY, 0.0f, maxScroll(*d, font));
            ui::CodeView view;
            view.area = er;
            view.gutterW = gutterW(*d, font);
            view.textX = er.x + view.gutterW;
            view.cell = font.cellW();
            view.lineH = font.lineHeight();
            view.active = !promptOpen;
            if (caretOn) view.caret = caret.caret(*d);
            view.draw(p, *d, code);
            mini.draw(p, *d, miniR(), view.lineH, er.h, maxScroll(*d, font), miniDrag, code);
            const Rect bar2{er.right() - 12 * s, er.y, 12 * s, er.h};
            if (maxScroll(*d, font) > 0) p.scrollbar(ui::scrollThumb(bar2.x + 3 * s, 5 * s, er.y, er.h, er.h + maxScroll(*d, font), d->scrollY, maxScroll(*d, font), 24 * s));
        } else {
            dl.rect(font, er.x, er.y, er.w, er.h, code.bg);
            p.labelCenter(er.x + er.w / 2, er.y, er.h, "Open a file from the tree", theme.dim);
        }
        // tabs
        std::vector<ui::Tab> tabs;
        for (ui::Tab t : bar.placed) {
            const auto* td = static_cast<const TextDocument*>(t.key);
            t.active = t.live && td == d;
            t.hover = t.live && t.index == hoverTab;
            t.modified = t.live && td->modified();
            tabs.push_back(std::move(t));
        }
        ui::TabStyle ts;
        ts.iconSize = 16 * s;
        ts.closeSize = static_cast<int>(10 * s);
        ui::drawTabs(p, tabsR(), tabs, true, ts, [&](float x, float y, const std::string&, float) { Icons::glyph(dl, font, x, y, static_cast<int>(16 * s), mdi::File, theme.dim); },
                     [&](float x, float y, int size, Color c) { Icons::glyph(dl, font, x, y, size, mdi::Close, c); });
        // tree
        if (sidebar) {
            const Rect tr = treeR();
            dl.rect(font, tr.x, tr.y, tr.w, tr.h, kPanel);
            p.label(14 * s, 0, 40 * s, tree.isOpen() ? tree.rootName() : "No folder", theme.dim);
            const auto& rows = tree.rows();
            ui::TreeView tv = treeView;
            tv.rowH = std::round(26 * s);
            tv.chevronSize = static_cast<int>(9 * s);
            const std::string curPath = d ? d->path : std::string();
            tv.draw(p, tr, listR(), treeScroll, static_cast<int>(rows.size()),
                    [&](int i) {
                        const auto& r = rows[static_cast<std::size_t>(i)];
                        ui::TreeRow row;
                        row.depth = r.depth; row.branch = r.node->dir; row.expanded = r.node->expanded;
                        row.active = r.node->path.string() == curPath;
                        return row;
                    },
                    [&](int i, const ui::TreeRow& info, float y, float x) {
                        const auto& r = rows[static_cast<std::size_t>(i)];
                        Icons::glyph(dl, font, x, y + (tv.rowH - 16 * s) / 2, static_cast<int>(16 * s), r.node->dir ? mdi::Folder : mdi::File, theme.dim);
                        p.label(x + 24 * s, y, tv.rowH, r.node->name, info.active ? theme.text : theme.dim, tr.right() - 8 * s);
                    });
        }
        // prompt + status
        const float sh = statusH();
        if (promptOpen) {
            std::vector<ui::PromptField> f(1);
            static_cast<LineEdit&>(f[0]) = prompt;
            f[0].label = "Go to line";
            ui::PromptStyle ps;
            ui::drawPromptBar(p, {er.x, er.bottom(), er.w, promptH()}, promptH(), f, 0, caretOn, ps, nullptr, nullptr);
        }
        dl.rect(font, 0, height - sh, width, sh, kBackground);
        if (d) {
            ui::StatusRow row(p, {0, height - sh, width, sh}, width - 16 * s, 18 * s);
            row.text(d->lang ? d->lang->name : "Plain Text", theme.text);
            row.text(d->buf.crlf() ? "CRLF" : "LF", theme.dim);
            row.text(std::format("Ln {}, Col {}", d->cursor.line + 1, displayCol(d->buf.line(d->cursor.line), d->cursor.col, d->tabWidth) + 1), theme.dim);
        }
        p.label(14 * s, height - sh, sh, message.empty() ? (d ? d->path : std::string()) : message, theme.dim, width * 0.6f);
    }

    // ---- input
    void onKey(Window& win, const KeyEvent& k, bool& running, FontAtlas& font) {
        message.clear();
        if (promptOpen) {
            if (k.key == Key::Escape) { promptOpen = false; return; }
            if (k.key == Key::Enter) {
                if (TextDocument* d = doc()) { d->gotoLine(std::atoi(prompt.text.c_str()) - 1); ui::revealCursor(*d, editorR().h, editorR().w, font.lineHeight(), font.cellW()); }
                promptOpen = false;
                return;
            }
            prompt.key(k, [&] { return win.clipboard(); }, [&](const std::string& t) { win.setClipboard(t); });
            return;
        }
        if (k.ctrl && !k.alt && k.key == Key::Char) {
            switch (k.ch) {
                case 'q': running = false; return;
                case 's': save(); return;
                case 'w': closeTab(cur); return;
                case 'b': sidebar = !sidebar; return;
                case 'g': promptOpen = true; prompt = {}; return;
                default: break;
            }
        }
        TextDocument* d = doc();
        if (!d) return;
        const ui::EditorClipboard clip{[&] { return win.clipboard(); }, [&](const std::string& t) { win.setClipboard(t); }};
        if (ui::editorKey(*d, k, static_cast<int>(editorR().h / font.lineHeight()), clip)) ui::revealCursor(*d, editorR().h, editorR().w - gutterW(*d, font), font.lineHeight(), font.cellW());
    }
    Pos posAt(TextDocument& d, FontAtlas& font) {
        const Rect er = editorR();
        return ui::posAtPoint(d, er, er.x + gutterW(d, font), font.lineHeight(), font.cellW(), mx, std::clamp(my, er.y, er.bottom() - 1));
    }
    void onButton(Button b, bool pressed, FontAtlas& font) {
        if (!pressed) { dragging = miniDrag = false; return; }
        if (b != Button::Left) return;
        if (tabsR().contains(mx, my)) {
            if (const int i = bar.tabAt(mx, my); i >= 0) { if (bar.onClose(i, mx, my)) closeTab(i); else cur = i; }
            return;
        }
        if (sidebar && listR().contains(mx, my)) {
            const auto& rows = tree.rows();
            if (const int i = treeView.rowAt(listR(), treeScroll, mx, my, static_cast<int>(rows.size())); i >= 0) {
                FileNode& n = *rows[static_cast<std::size_t>(i)].node;
                tree.select(n.path.string());
                if (n.dir) tree.toggle(n); else open(n.path);
            }
            return;
        }
        TextDocument* d = doc();
        if (!d) return;
        if (ui::Minimap::hit(miniR(), scale, mx, my)) { miniDrag = true; d->targetY = mini.jumpTarget(*d, miniR(), scale, maxScroll(*d, font), font.lineHeight(), editorR().h, my); return; }
        if (editorR().contains(mx, my)) dragging = ui::pressInText(*d, posAt(*d, font), false, clicks, mx, my, scale);
    }
    void onMove(float x, float y, FontAtlas& font) {
        mx = x; my = y;
        hoverTab = tabsR().contains(mx, my) ? bar.tabAt(mx, my) : -1;
        TextDocument* d = doc();
        if (!d) return;
        if (miniDrag) d->targetY = mini.jumpTarget(*d, miniR(), scale, maxScroll(*d, font), font.lineHeight(), editorR().h, my);
        else if (dragging) ui::dragSelect(*d, editorR(), font.lineHeight(), posAt(*d, font), my);
    }
    void onScroll(float dy, FontAtlas& font) {
        if (sidebar && treeR().contains(mx, my)) { treeScroll = std::max(0.0f, treeScroll + dy); return; }
        if (TextDocument* d = doc()) d->targetY = std::clamp(d->targetY + dy, 0.0f, maxScroll(*d, font));
    }
};

void setup(Editor& ed, FontAtlas& font, const std::vector<std::string>& args) {
    ed.code.bg = Color::rgb(0x0a0b0d);
    std::string err;
    for (const auto& a : args) {
        std::error_code ec;
        if (fs::is_directory(a, ec)) ed.tree.open(a, err);
        else ed.open(a);
    }
    if (!ed.tree.isOpen()) ed.tree.open(fs::current_path(), err);
    (void)font;
}

}  // namespace

int main(int argc, char** argv) {
    std::string soft;
    std::vector<std::string> args;
    for (int i = 1; i < argc; ++i) {
        if (std::string_view(argv[i]) == "--soft" && i + 1 < argc) soft = argv[++i];
        else args.emplace_back(argv[i]);
    }
    FontAtlas font;
    if (auto r = font.load(); !r) { std::println(std::cerr, "edit: {}", r.error()); return 1; }
    Editor ed;
    setup(ed, font, args);

    if (!soft.empty()) {   // headless: one frame on the CPU
        font.setSizes(15.0f, 14.0f);
        ed.scale = 1;
        DrawList dl;
        if (ed.doc()) ed.caret.step(*ed.doc(), 0, font.cellW(), font.lineHeight(), 1, 600, 400, 0, true);
        ed.draw(dl, font);
        SoftRenderer sr;
        std::vector<std::uint8_t> px;
        sr.render(dl, font, kBackground, false, 900, 560, px);
        if (!writePng(soft, 900, 560, px)) { std::println(std::cerr, "edit: cannot write {}", soft); return 1; }
        return 0;
    }

    Window win;
    bool running = true, dirty = true;
    win.onResize = [&](int w, int h, float s) {
        ed.width = static_cast<float>(physical(w, s)); ed.height = static_cast<float>(physical(h, s));
        if (s != ed.scale) { ed.scale = s; font.setSizes(15.0f * s, 14.0f * s); }
        dirty = true;
    };
    win.onKey = [&](const KeyEvent& k) { ed.onKey(win, k, running, font); dirty = true; };
    win.onPointerMove = [&](float x, float y) { ed.onMove(x * ed.scale, y * ed.scale, font); dirty = true; };
    win.onPointerButton = [&](Button b, bool pressed, float x, float y) { ed.mx = x * ed.scale; ed.my = y * ed.scale; ed.onButton(b, pressed, font); dirty = true; };
    win.onScroll = [&](float, float dyPx, int, int stepsY) { ed.onScroll(stepsY != 0 ? static_cast<float>(stepsY) * 3 * font.lineHeight() : dyPx * ed.scale, font); dirty = true; };
    win.onClose = [&] { running = false; };
    if (auto r = win.create("darksister - edit", 1100, 700, {.appId = "darksister-edit"}); !r) { std::println(std::cerr, "edit: {}", r.error()); return 1; }
    ed.scale = win.scale();
    ed.width = static_cast<float>(physical(win.width(), ed.scale));
    ed.height = static_cast<float>(physical(win.height(), ed.scale));
    font.setSizes(15.0f * ed.scale, 14.0f * ed.scale);

    Renderer ren;
    ren.configure({});
    ren.setSoftwarePresenter([&](std::span<const std::uint8_t> px, int w, int h, std::span<const IRect> damage) { return win.presentPixels(px, w, h, damage); }, win.supportsAlpha());
    if (auto r = win.usingX11() ? ren.initX11(win.x11WindowId()) : ren.init(win.display(), win.surface()); !r) { std::println(std::cerr, "edit: {}", r.error()); return 1; }

    DrawList dl;
    auto last = std::chrono::steady_clock::now(), blink = last;
    while (running && win.pump(dirty ? 0 : 250)) {
        const auto now = std::chrono::steady_clock::now();
        const float dt = std::chrono::duration<float>(now - last).count();
        last = now;
        if (now - blink > std::chrono::milliseconds(530)) { ed.caretOn = !ed.caretOn; blink = now; dirty = true; }
        if (TextDocument* d = ed.doc()) {
            const Rect er = ed.editorR();
            const float tx = ed.gutterW(*d, font) + static_cast<float>(displayCol(d->buf.line(d->cursor.line), d->cursor.col, d->tabWidth)) * font.cellW();
            if (ed.caret.step(*d, tx, font.cellW(), font.lineHeight(), ed.scale, er.w, er.h, dt, false)) dirty = true;
        }
        if (!dirty || !win.configured()) continue;
        ren.setExtent(static_cast<std::uint32_t>(ed.width), static_cast<std::uint32_t>(ed.height));
        ed.draw(dl, font);
        ren.render(dl, font, kBackground);
        dirty = false;
    }
    return 0;
}
