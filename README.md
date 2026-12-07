# darksister

A small UI framework for Linux desktop applications: a native **Wayland** window and a **Vulkan 1.3** renderer, written as
**C++23 modules** (`import std;`). No UI toolkit, no X11, no scene graph: your program builds a list of rectangles, glyphs and
pictures every frame and darksister puts it on the screen, crisp at any scale, translucent and blurred where the compositor allows.

It was written for the [Daemon IDE](https://github.com/fus0g/Daemon), which draws everything it shows through it.

![hello example](docs/hello.png)

## What is in it

| Module | What it gives you |
|---|---|
| `darksister.wayland` | `Window`: xdg-shell window, server-side decorations, keyboard (xkbcommon, key repeat), pointer, scroll, clipboard, themed cursors, HiDPI with fractional scales (125%, 150%, ...), frame callbacks, background blur |
| `darksister.vulkan` | `Renderer`: one instanced-quad pipeline, glyph and picture atlases, translucent window, glass (blurred) quads, device-loss recovery, PNG screenshots; falls back to the CPU renderer when Vulkan cannot start |
| `darksister.raster` | `SoftRenderer`: draws a `DrawList` on the CPU with the same result as the Vulkan pipeline (used as the fallback when Vulkan is unusable, for tests, and for headless screenshots) |
| `darksister.draw` | `DrawList` (rectangles, rounded rects, rings, glyphs, text on a grid or proportional, images) and `Color` |
| `darksister.font` | `FontAtlas`: system font discovery, a code (monospace) face and a UI (proportional) face, a heading size, glyph rasterisation with stb_truetype, the icon font, and **text shaping**: HarfBuzz (kerning, ligatures, Arabic joining, Indic and other complex scripts), mixed left-to-right and right-to-left text, and per-character font fallback from the installed fonts |
| `darksister.path` | `Path` (lines, quadratic and cubic curves, rounded rectangles, ellipses, polygons), filled (non-zero or even-odd) or stroked (width, caps, joins, miter limit): `DrawList::fillPath` / `strokePath` |
| `darksister.bidi` | the Unicode Bidirectional Algorithm (UAX #9), passing all 91,707 cases of the official conformance test |
| `darksister.image` | PNG, JPEG, GIF, BMP (stb_image) and SVG (NanoSVG) decoding, mip pyramids, an image atlas |
| `darksister.icons` | Material Design Icons glyphs, and a small vector icon toolkit (rounded rects, circles, capsules, polygons, rings) for icons you draw yourself |
| `darksister.lineedit` | `LineEdit`: the model of a one-line text field: caret, selection, word moves, clipboard, undo |
| `darksister.input` | `KeyEvent`, `Key`, `Button` |
| `darksister.geometry` | `Rect` |
| `darksister.util` | UTF-8 helpers, `readFile`, a PNG writer, a log sink |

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

A complete program is `examples/hello/main.cpp`. The shape of every darksister program:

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

- Linux and Wayland only for now. There is no X11 backend yet. (Without a usable Vulkan driver it draws on the CPU.)
- The C++23 module toolchain is young: use a recent GCC and CMake. Installed C++ module packages are fragile across compilers and
  flags, so darksister is consumed from source (FetchContent or `add_subdirectory`); there is no `install(EXPORT)` package.
- Text shaping covers UI text; a text field's caret and selection follow code points, which is right for left-to-right text but not yet
  for editing right-to-left text. Colour emoji fonts are not drawn (stb_truetype renders outlines only).
- It is a rendering and windowing layer, not a widget set: layout, focus, buttons, lists and so on are yours to build
  (`LineEdit` is the one editing model it ships).

## Licence

MIT (`LICENSE`). Bundled third-party files keep their own licences: see `THIRD_PARTY_NOTICES.md`.
