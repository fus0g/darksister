# darksister

A small UI framework for Linux desktop applications: a native **Wayland** window and a **Vulkan 1.3** renderer, written as
**C++23 modules** (`import std;`). No UI toolkit, no X11, no scene graph: your program builds a list of rectangles, glyphs and
pictures every frame and darksister puts it on the screen, crisp at any scale, translucent and blurred where the compositor allows.

It was written for the [Daemon IDE](https://github.com/fus0g/Daemon), which draws everything it shows through it.

![hello example](docs/hello.png)

## What is in it

| Module | What it gives you |
|---|---|
| `darksister.x11` / `darksister.x11window` | the X11 backend of `Window`: a client for the X11 core protocol spoken directly over the display's socket (no libxcb, no Xlib), and the window built on it: input, clipboard, cursors, window-manager state, `PutImage` presentation |
| `darksister.wayland` | `Window` (Wayland, or X11 when there is no compositor): xdg-shell window, server-side decorations, keyboard (xkbcommon, key repeat), pointer, scroll, clipboard, themed cursors, HiDPI with fractional scales (125%, 150%, ...), frame callbacks, background blur |
| `darksister.vulkan` | `Renderer`: one instanced-quad pipeline, glyph and picture atlases, translucent window, glass (blurred) quads, device-loss recovery, PNG screenshots; falls back to the CPU renderer when Vulkan cannot start |
| `darksister.raster` | `SoftRenderer`: draws a `DrawList` on the CPU with the same result as the Vulkan pipeline (used as the fallback when Vulkan is unusable, for tests, and for headless screenshots) |
| `darksister.draw` | `DrawList` (rectangles, rounded rects, rings, glyphs, text on a grid or proportional, images) and `Color` |
| `darksister.font` | `FontAtlas`: system font discovery, a code (monospace) face and a UI (proportional) face, a heading size, glyph rasterisation with stb_truetype, the icon font, and **text shaping**: HarfBuzz (kerning, ligatures, Arabic joining, Indic and other complex scripts), mixed left-to-right and right-to-left text, and per-character font fallback from the installed fonts |
| `darksister.path` | `Path` (lines, quadratic and cubic curves, rounded rectangles, ellipses, polygons), filled (non-zero or even-odd) or stroked (width, caps, joins, miter limit): `DrawList::fillPath` / `strokePath` |
| `darksister.bidi` | the Unicode Bidirectional Algorithm (UAX #9), passing all 91,707 cases of the official conformance test |
| `darksister.image` | PNG, JPEG, GIF, BMP (stb_image) and SVG (NanoSVG) decoding, mip pyramids, an image atlas |
| `darksister.icons` | Material Design Icons glyphs, and a small vector icon toolkit (rounded rects, circles, capsules, polygons, rings) for icons you draw yourself |
| `darksister.textbuffer` / `darksister.textdocument` | `TextBuffer`: lines of UTF-8 with grouped, coalescing undo and redo; `TextDocument`: a buffer with cursor and selection and the editing commands of a code editor (word moves, auto-closed brackets and quotes, indentation detection, line moves, comments, find and replace, bracket matching, atomic saving) |
| `darksister.syntax` | a table-driven, line-oriented syntax highlighter for 14 languages: C, C++ (with raw strings), GLSL, Python, Rust, JavaScript, TypeScript, Go, Java, shell, JSON, CMake, config files and Lua |
| `darksister.markdown` | a CommonMark / GitHub-flavoured Markdown parser (headings, lists, task lists, quotes, code, tables, links, images, HTML `<img>`) to a block tree |
| `darksister.mdview` | lays a parsed Markdown document out for a width: positioned text runs, boxes, link rectangles, heading anchors, pictures, syntax-highlighted code blocks; colours from an `MdTheme` |
| `darksister.filetree` | `FileTree`: a lazily loaded directory tree (folders first, expand, select, reveal), `DirWatcher` (inotify) and `fsops`: create, rename, copy, move, duplicate-name, delete and a freedesktop trash |
| `darksister.codeview` | `ui::CodeView` (plus `Minimap`, `CaretAnimator`, `ClickCounter`, `posAtPoint`, `pressInText`, `dragSelect`): draws a `TextDocument` as a code editor on a character grid: current-line highlight, selection, bracket match, indent guides, syntax-coloured text, the caret and the line-number gutter; hooks for everything an IDE adds (find matches, inline hints, diagnostics, blame, version-control marks) |
| `darksister.panels` | Panels: a header band with text tabs and buttons, a scrolling line view (hover, text selection, per-row extras, scrollbar, follow-the-end), and the row-selection model with the text to copy |
| `darksister.splits` | Editor panes in a tree of splits: layout with minimum sizes, divider hit test and drag, splitting a leaf, pruning empty leaves, and the drop zones for dragging a tab |
| `darksister.controls` | Bars, lists and popups: outlined icon pills, a right-aligned status row, a scrolling selectable list box with keyboard navigation, a popup list with icons, details and footer (completion), a prompt bar of labelled text fields (find, go to line) |
| `darksister.dialog` | What a modal dialog is made of (and a settings page): toggle switch, number stepper, round and flat icon buttons, section rows, dimmed backdrop and centred panel, hit regions with hover and double-click (`ui::Hits`), buttons, text fields, check boxes, option chips, action rows, the two-island split panel |
| `darksister.widgets` | `ui::Painter` (labels, glass panels, scrollbars), `ui::Menu` (context menus and dropdowns: placement, hover, keys), `ui::TreeView` + `ui::treeKey` (a scrolling hierarchy: backgrounds, indent guides, arrows, keyboard navigation, hit-testing), `ui::drawTabs` (a tab strip), `ui::tooltip`, text-field helpers for `LineEdit` (caret from x, selection), `ui::drawTerminal` (draws a `Terminal`: colours, selection, cursor); colours from a `ui::Theme` |
| `darksister.terminal` | `Terminal`: a VT100 / xterm terminal emulator (screen, scrollback, 256 and true colour, alternate screen, scroll regions, bracketed paste, window titles); feed it a program's output and draw its grid |
| `darksister.lineedit` | `LineEdit`: the model of a one-line text field: caret, selection, word moves, clipboard, undo |
| `darksister.process` | `Process`: child processes with non-blocking pipes, a pseudo-terminal option, `findExecutable`, `runCapture` |
| `darksister.pdf` | `PdfPages` (background page rendering with poppler's `pdfinfo` / `pdftoppm`, no library to link) and `PdfView` (scrolling column of pages, zoom, SyncTeX marks) |
| `darksister.synctex` | `SyncTeX`: reads `.synctex(.gz)` and maps source lines to PDF places and back |
| `darksister.pictures` | `PictureCache`: keyed pictures over the colour atlas, packed on demand, LRU-limited |
| `darksister.filedialog` | `FileDialog`: the desktop's own open / save / folder chooser (zenity or kdialog) run asynchronously |
| `darksister.input` | `KeyEvent`, `Key`, `Button` |
| `darksister.geometry` | `Rect` |
| `darksister.util` | UTF-8 helpers, display columns with tabs, `readFile`, `writeFile`, `writeFileAtomic`, a PNG writer, a log sink |

Everything is in namespace `darksister`.

## Requirements

Linux with a Wayland compositor and a Vulkan 1.3 driver, and the toolchain that C++23 modules with `import std;` need today:

- GCC 15 or newer (developed with GCC 16)
- CMake 4.3 or newer and Ninja (the `import std` gate is still experimental in CMake 4.3)
- development files for `wayland-client`, `wayland-cursor`, `xkbcommon`, `wayland-scanner`, and the Vulkan headers and loader
- `glslc` (or `libshaderc_shared`, in which case a small helper tool is built)

## Build and run the example

```sh
cmake -S . -B build -G Ninja
cmake --build build
./build/tests/darksister_tests
./build/examples/hello/hello                       # Esc closes it
./build/examples/hello/hello --screenshot out.png  # renders one frame and exits
./build/examples/edit/edit src/ .                  # a small code editor: file tree, tabs, code view, minimap, go-to-line
```

## Use it in your project

darksister is meant to be built together with your program, as a CMake sub-project:

```cmake
cmake_minimum_required(VERSION 4.3)
set(CMAKE_EXPERIMENTAL_CXX_IMPORT_STD "451f2fe2-a8a2-47c3-bc32-94786d8fc91b")   # before project()
set(CMAKE_CXX_STANDARD 23)
set(CMAKE_CXX_MODULE_STD ON)
project(myapp LANGUAGES C CXX)

include(FetchContent)
FetchContent_Declare(darksister GIT_REPOSITORY https://github.com/fus0g/darksister.git GIT_TAG v0.1.0)
FetchContent_MakeAvailable(darksister)

add_executable(myapp main.cpp)
target_link_libraries(myapp PRIVATE darksister::darksister)
```

(`add_subdirectory` of a checkout works the same way. To work on darksister and your program together, pass
`-DFETCHCONTENT_SOURCE_DIR_DARKSISTER=/path/to/darksister`.)

`examples/edit/main.cpp` is a small editor made only of darksister parts (file tree, tabs, code view with minimap, caret animation and mouse selection, status row, prompt bar): the skeleton to start an IDE from.

![edit example](docs/edit.png)

A complete minimal program is `examples/hello/main.cpp`. The shape of every darksister program:

```cpp
import std;
import darksister.draw;
import darksister.font;
import darksister.geometry;
import darksister.vulkan;
import darksister.wayland;
using namespace darksister;

int main() {
    FontAtlas font;   font.load();                       // finds system fonts; options: FontSources
    Window win;       win.create("My app", 900, 560, {.appId = "my-app"});
    Renderer ren;     ren.init(win.display(), win.surface());
    font.setSizes(15.0f * win.scale(), 14.0f * win.scale());       // win.scale() is a float: 1, 1.25, 1.5, 2 ...
    DrawList dl;
    while (win.pump(250)) {                              // dispatches events; callbacks: onKey, onPointerMove, onResize...
        ren.setExtent(physical(win.width(), win.scale()), physical(win.height(), win.scale()));   // round(size * scale)
        dl.clear();
        dl.rect(font, 40, 40, 300, 120, Color::rgb(0x15171d), 14);
        dl.uiText(font, 60, 60, "Hello", Color::rgb(0xd6d9e0));
        ren.render(dl, font, Color::rgb(0x0b0c10));
    }
}
```

## It reads no environment variables

Everything a program might want to tune is an option you pass in, so the library never surprises an application:

| Option | What it controls |
|---|---|
| `WindowConfig` (`Window::create`) | the Wayland app id (match your `.desktop` file), the themed icon name, and a forced scale for testing |
| `RendererConfig` (`Renderer::configure`, before `init`) | the application name shown to the Vulkan driver, validation layers, which GPU, opaque window, simulated device loss, `SoftwareMode` (Auto / Never / Always) |
| `FontSources` (`FontAtlas::load`) | preferred code, UI and symbol font files, extra folders for the icon font |
| `setLogSink` | where the library's few diagnostic messages go (default: stderr) |

(The standard `XCURSOR_THEME` and `XCURSOR_SIZE` are honoured for the mouse cursor, as every Wayland client does.)

## No usable Vulkan? It draws on the CPU

Give the renderer a presenter and it falls back by itself when Vulkan cannot start (a virtual machine, an old GPU, no driver):

```cpp
ren.setSoftwarePresenter([&](std::span<const std::uint8_t> px, int w, int h) { return win.presentPixels(px, w, h); });
```

`SoftRenderer` is the same renderer as a plain function, so tests and tools can render a `DrawList` to pixels with no window and no
GPU (`hello --soft out.png`). On the example frame it matches the GPU's pixels to within 1/255 per channel.

## Text

`DrawList::uiText` and `titleText` shape what they draw: kerning and ligatures, Arabic and Hebrew (right to left, and mixed with
English in one line), Devanagari and other Indic scripts, and characters the chosen font lacks are taken from an installed font that
has them (found by file name, loaded the first time they are needed; no fontconfig). Shaped strings are cached, so drawing the same label
every frame costs a lookup. `FontAtlas::shapeUi` gives the glyphs and their clusters if you need to lay text out yourself.

The code font (`DrawList::text`) stays on a fixed character grid on purpose, as an editor needs: one cell per code point, with
the same font fallback for missing characters, but no shaping.

## Wayland and X11

`Window::create` picks the windowing system: a Wayland compositor if one answers, otherwise an X server (`$DISPLAY`). Force one with
`WindowConfig::backend`. Nothing else in your program changes: the same callbacks, the same logical coordinates and scale, the same
`presentPixels` and clipboard. Two things to do for X11 to look right, both one line:

```cpp
ren.setSoftwarePresenter([&](std::span<const std::uint8_t> px, int w, int h) { return win.presentPixels(px, w, h); },
                         win.supportsAlpha());   // false on X11: the frame is drawn opaque
```

On X11 initialise the renderer with `ren.initX11(win.x11WindowId())` instead of `ren.init(win.display(), win.surface())` (`win.usingX11()` tells which; `display()` and `surface()` are null there). Both use the GPU; the CPU renderer is the fallback in either case. The scale on X11 comes from
`Xft.dpi` (120 dpi is 125%, 144 dpi is 150%) unless `WindowConfig::forceScale` is set.

## Layout

`darksister.layout` is a flexbox-style engine. It only does arithmetic, so use it with or without the rest:

```cpp
layout::Tree tree;
layout::Style column; column.direction = layout::Direction::Column; column.padding = layout::Edges::all(8); column.rowGap = 4;
const auto root = tree.add(column);
layout::Style bar; bar.height = layout::Length::px(28);                 // full width (the default stretch), 28 px high
const auto toolbar = tree.add(bar, root);
layout::Style body; body.grow = 1;                                       // takes what is left
const auto content = tree.add(body, root);
const auto label = tree.add({}, toolbar, [&](float availW, float) {      // a leaf with a content size of its own
    return layout::Size{measureText(availW), 18};
});
tree.compute(root, windowWidth, windowHeight);
const Rect r = tree.pixels(content, scale);                              // absolute, edges on whole device pixels
```

Sizes are border-box, in logical pixels, and each node's rectangle is relative to its parent. Changing a style or calling `markDirty` on a
leaf whose content changed marks that node and its ancestors dirty; the next `compute` redoes only those branches, and does nothing at all
when nothing changed.

## Only what changed

A program draws its whole `DrawList` every frame; `DamageTracker` says which pixels differ from the previous frame:

```cpp
DamageTracker tracker;
const Damage d = tracker.update(drawList, clearColor, widthPx, heightPx);
if (d.full) { /* everything */ } else for (const IRect& r : d.rects) { /* just these */ }
```

On the CPU path (the fallback, and X11 without Vulkan) the renderer does this by itself: it redraws only the damaged rectangles
(`SoftRenderer::renderRegions`) and hands the presenter the damage, so a blinking caret costs about 3 ms instead of a full 100 ms frame and
only the changed pixels are copied and sent (Wayland shared memory, X11 `PutImage`). Give the renderer a presenter that takes the damage:

```cpp
ren.setSoftwarePresenter([&](std::span<const std::uint8_t> px, int w, int h, std::span<const IRect> damage) {
    return win.presentPixels(px, w, h, damage);
}, win.supportsAlpha());
```

The result is exact: redrawing only the reported rectangles gives the same bytes as a full redraw (a randomised test checks that). A change
under a glass quad counts as a change of everything. Call `Renderer::invalidate()` when the pixels were lost.

## Vector paths

```cpp
Path heart;
heart.moveTo(0, 12).cubicTo(-38, -14, -14, -40, 0, -16).cubicTo(14, -40, 38, -14, 0, 12).close();
dl.fillPath(font, 100, 100, heart, Color::rgb(0xe0454d));
dl.strokePath(font, 200, 100, heart, StrokeStyle{.width = 3, .join = LineJoin::Round}, Color::rgb(0xffffff));
```

A path is rasterised once into an anti-aliased coverage mask (exact horizontal coverage, 16 sub-scanlines) that is cached in the font atlas
and drawn like a glyph, so the GPU and the CPU renderer show the same pixels, there is no second pipeline to keep in step, and a path that
does not change costs one textured quad per frame. A path that changes every frame is re-rasterised on the CPU each frame, so animate
large shapes sparingly; shapes over about 2000 pixels across are not drawn.

## The icon font

`darksister.icons` can draw Material Design Icons (`mdi::Cog`, ... code points; any other code point works too). The font
file `third_party/fonts/materialdesignicons.ttf` is found next to a build from this source tree, in `<program>/../share/darksister`,
and in any folder you list in `FontSources::iconDirs`. Programs that are installed should install the font with themselves
(`DARKSISTER_ICON_FONT` is set to its path when darksister is used as a sub-project). Without it everything else still works.

## Limits to know about

- Linux only. Wayland is the main target; **X11 works too**, on the GPU: the Vulkan driver needs an xcb connection for the window, which darksister
  opens with libxcb loaded at run time (nothing links against it; without libxcb or the driver's X11 support the CPU renderer takes over).
  Under a compositing manager an X11 window gets a 32 bit ARGB visual, so translucent chrome works (and blur on KWin, through its X11 property).
  X11 also has compose / dead keys, large clipboard text (INCR) and file drops (XDND). Not covered on X11: input methods (XIM / IBus / Fcitx),
  drag and drop *sources* and non-file drops, and screens that are not 24 / 30 / 32 bit TrueColor. File drops are not delivered on Wayland yet.
- The C++23 module toolchain is young: use a recent GCC and CMake. Installed C++ module packages are fragile across compilers and
  flags, so darksister is consumed from source (FetchContent or `add_subdirectory`); there is no `install(EXPORT)` package.
- Text shaping covers UI text; a text field's caret and selection follow code points, which is right for left-to-right text but not yet
  for editing right-to-left text. Colour emoji fonts are not drawn (stb_truetype renders outlines only).
- It is a rendering and windowing layer, not a widget set: layout, focus, buttons, lists and so on are yours to build
  (`LineEdit` is the one editing model it ships).

## Licence

MIT (`LICENSE`). Bundled third-party files keep their own licences: see `THIRD_PARTY_NOTICES.md`.
