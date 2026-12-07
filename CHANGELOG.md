# Changelog

All notable changes are listed here. The format follows [Keep a Changelog](https://keepachangelog.com/en/1.1.0/) and the project
uses [Semantic Versioning](https://semver.org/); while the major version is 0, any release may change the API.

## [0.3.0] - 2026-12-07

### Added
- Fractional scaling: `Window` follows the compositor's `wp_fractional_scale_v1` (125%, 150%, ...) through `wp_viewporter`; the buffer is `round(size * scale)` pixels. `physical(logical, scale)` rounds a length the same way. `WindowConfig::forceScale` pretends to a scale for testing, and `hello --scale 1.5` shows it.

### Changed
- **API:** `Window::scale()` returns a `float` and `Window::onResize` takes `(int w, int h, float scale)` (was `int`). Compositors without the protocols keep the whole-number scale as before.

## [0.2.1] - 2026-12-07

### Changed
- The CPU renderer is about six times faster: a full 1280x800 frame of the Daemon IDE takes 47 ms instead of 278 ms (spans for the flat inside of rectangles, a direct copy for glyphs, and skipping the empty inside of corner masks and outlines). The output is unchanged: the same frame still matches the GPU to within 1/255.

## [0.2.0] - 2026-12-07

### Added
- Software fallback: `Renderer` draws with `SoftRenderer` when Vulkan cannot start (`RendererConfig::software`: Auto / Never / Always), presenting through `Window::presentPixels` (a shared-memory buffer) which a program passes with `Renderer::setSoftwarePresenter`. `hello --software` forces it.
- `darksister.raster`: `SoftRenderer`, a CPU renderer for a `DrawList` with the same meaning as the Vulkan pipeline (rectangles, rounded corners, rings, glyphs, pictures, Erase and Glass). On the `hello` frame it matches the GPU's pixels to within 1/255 per channel. `hello --soft out.png` renders without a window or a GPU.

## [0.1.0] - 2026-12-07

First release: the Wayland window, Vulkan renderer, drawing, fonts, images, icons and line-editor model that the Daemon IDE is
built on, as a library of its own (MIT). It reads no environment variables; everything is an option (`WindowConfig`,
`RendererConfig`, `FontSources`, `setLogSink`). Includes the `hello` example, a test suite and `tools/check-standalone.sh`.
