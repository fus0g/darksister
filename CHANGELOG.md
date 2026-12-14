# Changelog

All notable changes are listed here. The format follows [Keep a Changelog](https://keepachangelog.com/en/1.1.0/) and the project
uses [Semantic Versioning](https://semver.org/); while the major version is 0, any release may change the API.

## [0.32.0] - 2026-12-14

### Added
- Touchpad: `onPinch` (two-finger pinch, through the pointer-gestures protocol) and `onScrollStop` (the fingers left the pad, for momentum
  scrolling). Wayland only: the X11 backend never calls them.

## [0.31.0] - 2026-12-13

### Added
- `json`: a small JSON value, parser and serialiser.
- `lsp`: a client for language servers that check documents (diagnostics, quick fixes, the server's own requests).

## [0.30.0] - 2026-12-13

### Added
- `widgets`: `ui::scrollThumbH`, the thumb of a horizontal scrollbar.
- `pdf`: `PdfView` draws a horizontal scrollbar when the page is wider than the view; `trackX()` says where.

## [0.29.0] - 2026-12-13

### Added
- `widgets`: `ui::CardGrid`, the layout and keyboard movement of a gallery of picture cards.

## [0.28.0] - 2026-12-12

### Changed
- `pdf`: words are numbered column by column, not straight across the page. `rangeText` gives running text (paragraphs joined, broken words put back together). `lineRange`, `paragraphRange`. Ligatures are expanded.

## [0.27.1] - 2026-12-12

### Fixed
- `update`: a download was refused when the repository's name on GitHub differed from the configured one only in capitals.

## [0.27.0] - 2026-12-12

### Added
- `pdf`: `PdfText` numbers its words and answers for selections (`wordAt`, `rangeRects`, `rangeText`).
- `pdfmarks`: highlight, underline, strike-through, box and note markings on a PDF, stored in a file of their own and re-attached to their words after the document changes.

## [0.26.0] - 2026-12-10

### Added
- `darksister.update`: finding out whether a newer release exists on GitHub and installing it the way this copy was installed (deb, rpm, Arch, Slackware, Void, snap, Flatpak, AppImage, portable archive). Detection of the install format, the release document, file names, install commands, SHA-256 verification (a release without a published digest is refused), downloads only from the program's own repository. A program calls `update::configure` once with its names.
- `toolchain::installPackages`: installs a tool with the system package manager through a graphical password prompt (`pkexec`), for tools that publish no binary.
- `toolchain::parseReleaseJson`: a GitHub release document as plain data.
- `SpellChecker::lookup` and `generation()`: spelling answers come from a worker thread and `lookup` never waits for hunspell.

### Fixed
- Drawing a screen of text no longer stops for every line hunspell has not checked yet (scrolling a very large file took seconds per frame).

## [0.25.0] - 2026-12-10

### Added
- `darksister.toolchain`: describes the external programs an application drives, detects them and their versions, downloads those that publish Linux binaries on GitHub (SHA-256 verified against the digest GitHub publishes, kept in `~/.local/share/<app>/tools`, nothing system-wide), and builds the package-manager command for the rest.

## [0.24.0] - 2026-12-10

### Added
- `ui::Painter::fit` (text cut to a width with an ellipsis) and `ui::Painter::wrap` (text broken at spaces into lines of at most a width).
- `darksister.git`: thin git integration over the `git` binary (status, line diff, blame, history with graph data, branches, stage/unstage/discard/commit, fetch/pull/push).
- `darksister.projsearch`: project-wide find and replace (matcher with case/word/regex, include/exclude globs, git-aware file listing, replace in text and files). `std::regex` lives in a plain translation unit (`regexbridge.cpp`) because GCC 15 cannot instantiate it from `import std`.

### Fixed
- The line-state enum of `darksister.syntax` is named, so a program can re-export its enumerators with `using` on GCC 15 (an unnamed enum has no linkage there).
- The window now asks the compositor for client-side decorations. It asked for server-side ones, so compositors that offer the protocol (COSMIC, KDE, wlroots) drew their own title bar and the program's own title bar disappeared. A compositor that still decorates the window is handled as before.

## [0.23.1] - 2026-12-10

### Changed
- `darksister.pdf`: resizing a PDF view no longer starts a `pdftoppm` per intermediate width. A page is drawn from its newest picture, scaled, and re-rendered only once the width has been steady for 140 ms and the picture would look soft; superseded renders are cancelled; first renders of wide pages show a quarter-area preview at once; render processes run at lower priority.
- `ImageAtlas::Size` is 4096 (was 2048): several full-width pages fit at once, where the old atlas overflowed and was repacked every frame.

## [0.23.0] - 2026-12-09

### Added
- `darksister.spell`: `SpellChecker`, spell checking through a persistent `hunspell -a` child (TeX mode, cached per line, suggestions, personal word list, installed languages).
- `darksister.search`: `searchFiles` (find in files: plain, whole word, case, regular expression, deadline) and `findInLine`.
- `darksister.pdf`: `PdfText`, word positions from `pdftotext -bbox` and a text search that returns page rectangles to highlight.

## [0.22.0] - 2026-12-09

### Added
- `darksister.process`: `Process` (non-blocking pipes, optional pseudo-terminal), `findExecutable`, `spawnDetached`, `Process::runCapture`.
- `darksister.pdf`: `PdfPages` renders pages in the background with poppler's command line tools, `PdfView` lays them out in a scrolling column with zoom, marks and cropped drawing (nothing paints outside its area).
- `darksister.synctex`: `SyncTeX` reads `.synctex` / `.synctex.gz` and answers forward and backward searches.
- `darksister.pictures`: `PictureCache`, keyed pictures packed into the colour atlas on demand with an LRU memory limit.
- `darksister.filedialog`: `FileDialog`, the desktop's file chooser (zenity / kdialog) run without blocking the program.
- `gunzip` in `darksister.image` (uses the inflate that ships with stb_image).
- Syntax: LaTeX (commands, environments, references, comments, inline and display math) and BibTeX.

## [0.21.0] - 2026-12-09

### Added
- `darksister.splits`, from the Daemon IDE: `ui::SplitNode<T>` (a tree whose leaves hold your own pane type) with `layoutSplits`, `gapAt`, `dragGap`, `splitLeaf`, `pruneSplits`, `leavesOf` / `splitsOf`, and `dropZoneAt` / `dropZoneRect` for dragging a tab into a pane or onto an edge.

## [0.20.0] - 2026-12-09

### Added
- In `darksister.controls`, the small parts side panels share: `ui::pillTabs` (text tabs with a soft background for the selected one), `ui::tintChip`, `ui::countBadge`, `ui::iconAction` (a square icon button that lights up under the pointer) and `ui::toolButton` (icon with an optional label).

## [0.19.0] - 2026-12-09

### Added
- `darksister.panels`, from the Daemon IDE: `ui::LogView` (a scrolling list of text lines in the code font with hover, selection highlight, per-row hooks, a scrollbar, an empty-state hint and follow-the-end), `ui::RowSel` with `ui::selectedRows` (a text selection across rows and the text to copy) and `ui::drawPanelHeader` (a band with text tabs, buttons and a close box, returning where each is).

## [0.18.0] - 2026-12-09

### Added
- `ui::editorKey` and `ui::revealCursor` in `darksister.codeview`: the standard editor key bindings (movement, editing, undo, clipboard, comment, duplicate, join, indent, move lines) and scrolling the cursor into view, so a program does not have to write them again.
- `examples/edit`: a small code editor made only of darksister parts (file tree, tabs, code view with minimap, caret animation, mouse selection, status row and go-to-line prompt). `edit --soft out.png file` draws a frame on the CPU without a window.

## [0.17.0] - 2026-12-09

### Added
- In `darksister.dialog`, the controls of a settings page: `ui::toggle` (on/off switch), `ui::stepper` (number with minus and plus), `ui::roundButton`, `ui::flatIconButton` (reset, clear) and `ui::sectionRow`. A control can be drawn without a hit region (`live = false`) for a row scrolled partly out of view.

## [0.16.0] - 2026-12-09

### Added
- In `darksister.codeview`: `ui::CaretAnimator` (the stretching, gliding caret), `ui::ClickCounter` (single, double and triple click), `ui::posAtPoint` (text position under the pointer, with a hook for inlays), `ui::pressInText` (place the cursor, select the word or the line) and `ui::dragSelect` (extend the selection and scroll when the pointer leaves the area). The editor now has its mouse and caret behaviour in the library, not only its drawing.

## [0.15.0] - 2026-12-09

### Added
- `darksister.controls`, from the Daemon IDE: `ui::pill`, `ui::centeredGlyph` and `ui::dot` (activity bar and toolbar), `ui::StatusRow` (segments laid out from the right edge), `ui::ListBox` (scroll, selection, hit test, keyboard navigation), `ui::drawPopup` with `ui::popupMetrics` and `ui::popupY` (a completion-style list with icons, details, scrollbar and a footer), and `ui::drawPromptBar` (labelled text fields at the bottom of a pane, with room for the program's own trailing controls).

## [0.14.0] - 2026-12-09

### Added
- `darksister.dialog`, from the Daemon IDE: the parts of a modal dialog. `ui::dimBackdrop` and `ui::modalPanel` (centred, kept off the edges, swallows clicks), `ui::Hits` (hit regions of the frame with hover, topmost wins, double-click detection), and the controls `ui::button`, `ui::textField`, `ui::checkbox`, `ui::chip`, `ui::actionRow` and `ui::splitPanel`, coloured by a `ui::DialogStyle`.

## [0.13.0] - 2026-12-09

### Added
- `ui::Minimap` (in `darksister.codeview`): the scaled-down document picture beside the editor, with its viewport slider, click-to-jump target and hit test. `ui::inScrollbar` and `ui::scrollbarDragTarget` give a scrolling view its scrollbar mouse handling.
- `ui::TabBar` (in `darksister.widgets`): the model of a tab strip. Animated widths and positions, closed tabs shrinking away as ghosts, shrinking and a wheel-scrolled window when there are too many tabs, hit-testing, and the drop position and marker of a dragged tab. `ui::Tab` gained `index` and `key`.

## [0.12.0] - 2026-12-09

### Added
- `darksister.codeview`, from the Daemon IDE: `ui::CodeView` draws a `TextDocument` as a code editor: current-line highlight, selection, matching-bracket outline, indent guides, syntax-coloured text on a fixed character grid with tabs and inline hints, the caret and the gutter with line numbers. Find matches, debugger lines, diagnostics, blame and version-control marks are drawn by the program through hooks (`lineBackground`, `afterText`, `afterCaret`, `gutterLine`, `afterGutter`).

## [0.11.0] - 2026-12-09

### Added
- `darksister.filetree`, from the Daemon IDE: `FileTree` (a lazily loaded directory tree with folders first, expand and collapse, selection, reveal), `DirWatcher` (inotify) and `fsops` (create file or folder, rename, copy, move, unique names, delete, and a freedesktop trash that stays on the same device).
- `ui::TreeView` and `ui::treeKey`: a scrolling, indented list of rows (file trees, outlines) that draws backgrounds, indent guides, expand arrows and the scrollbar and finds the row under the pointer, while the program draws what each row says; and the keyboard navigation (arrows, Home, End, PageUp, PageDown, Enter, open and close with Right and Left).
- `ui::drawTabs`: a tab strip with an active, hovered, modified (dot), fading and dragged state and close buttons; the program lays the tabs out and supplies the icons.

## [0.10.0] - 2026-12-08

### Added
- `darksister.mdview`: `mdLayout` lays a parsed Markdown document (`darksister.markdown`) out for a given width: text runs, boxes, link rectangles, heading anchors, pictures and syntax-highlighted code blocks, in the colours of an `MdTheme`.
- `darksister.widgets` (namespace `darksister::ui`), widgets from the Daemon IDE: `Painter` (labels aligned left, right or centred, a glass panel with a blurred body, scrollbars and `scrollThumb`), `Menu` (context menus and dropdowns: size and placement inside the window, item under the pointer, arrow keys over enabled items, separators, disabled and destructive items), `tooltip`, `caretFromX` and `fieldSelection` for `LineEdit` text fields, and `drawTerminal`, which draws a `Terminal` (colours, inverse, dim, bold, underline, strike-through, a selection, block or outline cursor). Colours come from a `Theme`.

## [0.9.0] - 2026-12-08

### Added
- A text-editing model, from the Daemon IDE: `darksister.textbuffer` (`TextBuffer`: lines of UTF-8 with grouped, coalescing undo and redo), `darksister.syntax` (`Highlighter`, `langForPath`: a line-oriented highlighter for 14 languages, C, C++, GLSL, Python, Rust, JavaScript, TypeScript, Go, Java, shell, JSON, CMake, config files and Lua) and `darksister.textdocument` (`TextDocument`: cursor, selection and the editing commands of a code editor, find and replace, bracket matching, indentation detection, loading and atomic saving). Nothing in it draws; draw the lines and tokens however you like.
- `darksister.markdown`: a CommonMark / GitHub-flavoured Markdown parser producing a block tree (`md::parse`).
- `darksister.terminal`: `Terminal`, a VT100 / xterm terminal emulator (pure logic: feed it bytes, read the grid), and `pasteText` for safe (bracketed) pastes.
- `darksister.util`: `displayCol` / `byteColAt` (columns with tabs), `writeFile` and `writeFileAtomic` (temporary file, fsync, rename; keeps permissions and symlinks).

## [0.8.1] - 2026-12-08

### Changed
- `layout::Style`, `Length` and `Edges` compare with `==`, and `Tree::setStyle` with an unchanged style does nothing, so a program can set every style each frame and still keep the cached layout.

## [0.8.0] - 2026-12-07

### Added
- `darksister.layout`: a flexbox-style layout engine. A `Tree` of nodes with a `Style` each (row / column, wrap, grow / shrink / basis, gap, padding, margin, justify / align, min / max sizes, percentages, absolute insets) gets a rectangle per node from `compute`. Leaves with a content size of their own (text, images) give a `MeasureFn`. Results are cached per node: a change marks the node and its ancestors dirty and only those branches are laid out again; a frame in which nothing changed costs nothing. `Tree::pixels` snaps edges to whole device pixels so neighbours share an edge. It only does arithmetic: nothing in it knows about drawing, windows or fonts.
- `darksister.damage`: `DamageTracker` compares each `DrawList` with the previous one and reports the pixel rectangles that differ (`Damage`), exactly: everything outside them looks the same as before. It sees moved, recoloured, added, removed and reordered quads, treats a change under a glass quad as total, and reports everything when the size, clear colour or atlas content changed.
- Partial redraw and presentation on the CPU path: `SoftRenderer::renderRegions` redraws only given rectangles and the renderer uses it with the tracker's rectangles (a small change on a 1280x800 frame takes about 3 ms instead of about 110 ms, with identical pixels). `Renderer::setSoftwarePresenter` also accepts a presenter that is told the damage, `Window::presentPixels(rgba, w, h, damage)` copies and reports only that part (Wayland: per buffer, since two buffers alternate; X11: only that part is sent), `Renderer::invalidate()` and `Renderer::lastDamage()`.
- `WindowCallbacks::onExpose` (X11 with GPU rendering and no compositing manager: the uncovered part is gone and the program draws again), `IRect`.

## [0.7.0] - 2026-12-07

### Added
- Vulkan on X11: `Renderer::initX11(windowId)` presents to an X11 window on the GPU. The driver's xcb connection comes from libxcb loaded at run time, so nothing new is linked; if it is missing, or the driver has no X11 support, the CPU renderer takes over as before.
- Translucent X11 windows: under a compositing manager (`_NET_WM_CM_S0` has an owner) the window gets a 32 bit ARGB visual, `Window::supportsAlpha()` is true and blur is requested with `_KDE_NET_WM_BLUR_BEHIND_REGION`.
- `darksister.compose`: dead keys and Compose sequences from the locale's Compose table (libxkbcommon), on both Wayland and X11.
- X11 clipboard text of any size (ICCCM INCR, both directions).
- X11 file drops (XDND 5, `text/uri-list`): `WindowCallbacks::onDropFiles`.
- `Window::x11WindowId()`, `X11Window::setBlur`, `Connection::createColormap`.

### Fixed
- `createWindow` wrote its attribute values in the wrong order when a border pixel was requested.

## [0.6.0] - 2026-12-07

### Added
- X11 support: `Window` opens an X11 window when no Wayland compositor answers (or `WindowConfig::backend` says so), with the same callbacks and coordinates: keyboard (core mapping, Caps Lock, AltGr, keypad, server auto-repeat folded into `repeat`), pointer and wheel, focus, resize, maximize / fullscreen / minimize, move and resize by the window manager, title and icon, cursors, the CLIPBOARD selection both ways, `Xft.dpi` scaling, and `presentPixels` with a cached frame that answers Expose. X11 is CPU-rendered (Vulkan on X11 needs libxcb), opaque, and `Window::supportsAlpha()` says so; pass it to `Renderer::setSoftwarePresenter`. `darksister.x11window` is the backend. The window tests run with `DARKSISTER_TEST_WINDOWS=1`.
- `darksister.x11`: a client for the X11 core protocol, spoken directly over the display's socket (no libxcb, no Xlib): authentication from `$XAUTHORITY`, requests and replies, events, BIG-REQUESTS, windows, properties, atoms, images (in strips), cursors, selections and the keyboard mapping. It is the base of the X11 window backend.

## [0.5.0] - 2026-12-07

### Added
- `darksister.path`: vector paths (lines, quadratic and cubic curves, rounded rectangles, ellipses, polygons) filled with the non-zero or even-odd rule or stroked with width, butt / square / round caps, miter / bevel / round joins and a miter limit. `DrawList::fillPath` and `strokePath` draw them through cached coverage masks, so the GPU and CPU renderers agree. `FontAtlas::findImage` and an offset on `FontAtlas::image` support it.

## [0.4.0] - 2026-12-07

### Added
- Text shaping: `DrawList::uiText` / `titleText` and the width functions (`uiWidth`, `titleWidth`, `uiEllipsize`) shape text with HarfBuzz and lay out mixed-direction text with the bidirectional algorithm. Characters missing from the font come from an installed font that has them (Arabic, Hebrew, Devanagari, Thai, CJK, symbols ...), chosen by file name and loaded on demand. `FontAtlas::shapeUi` / `shapeTitle` / `uiShapedGlyph` expose the result. Shaped strings are cached.
- `darksister.bidi`: the Unicode Bidirectional Algorithm (UAX #9, Unicode 18) with explicit embeddings, isolates, brackets and reordering. It passes all 91,707 cases of the official BidiCharacterTest.txt (a sample runs in the test suite; `DARKSISTER_BIDI_FULL=<file>` runs the whole file). The tables are generated by `tools/gen-bidi-data.py` from `third_party/unicode/`.
- HarfBuzz 15.2.0 is vendored (`third_party/harfbuzz`), for text shaping.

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
