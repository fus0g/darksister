# Changelog

All notable changes are listed here. The format follows [Keep a Changelog](https://keepachangelog.com/en/1.1.0/) and the project
uses [Semantic Versioning](https://semver.org/); while the major version is 0, any release may change the API.

## [0.2.0] - 2026-12-07

### Added
- Software fallback: `Renderer` draws with `SoftRenderer` when Vulkan cannot start (`RendererConfig::software`: Auto / Never / Always), presenting through `Window::presentPixels` (a shared-memory buffer) which a program passes with `Renderer::setSoftwarePresenter`. `hello --software` forces it.
- `darksister.raster`: `SoftRenderer`, a CPU renderer for a `DrawList` with the same meaning as the Vulkan pipeline (rectangles, rounded corners, rings, glyphs, pictures, Erase and Glass). On the `hello` frame it matches the GPU's pixels to within 1/255 per channel. `hello --soft out.png` renders without a window or a GPU.

## [0.1.0] - 2026-12-07

First release: the Wayland window, Vulkan renderer, drawing, fonts, images, icons and line-editor model that the Daemon IDE is
built on, as a library of its own (MIT). It reads no environment variables; everything is an option (`WindowConfig`,
`RendererConfig`, `FontSources`, `setLogSink`). Includes the `hello` example, a test suite and `tools/check-standalone.sh`.
