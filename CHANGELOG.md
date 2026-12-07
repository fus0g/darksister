# Changelog

All notable changes are listed here. The format follows [Keep a Changelog](https://keepachangelog.com/en/1.1.0/) and the project
uses [Semantic Versioning](https://semver.org/); while the major version is 0, any release may change the API.

## [0.1.0] - 2026-12-07

First release: the Wayland window, Vulkan renderer, drawing, fonts, images, icons and line-editor model that the Daemon IDE is
built on, as a library of its own (MIT). It reads no environment variables; everything is an option (`WindowConfig`,
`RendererConfig`, `FontSources`, `setLogSink`). Includes the `hello` example, a test suite and `tools/check-standalone.sh`.
