# Third-party notices

darksister itself is MIT-licensed (`LICENSE`). It bundles the following third-party files, which keep their own licences
(all are compatible with MIT; keep their licence texts when you redistribute them):

| Path | What | Licence |
|---|---|---|
| `third_party/stb/stb_truetype.h` | stb_truetype v1.28 (Sean Barrett) | Public domain / MIT (dual, text at the end of the file) |
| `third_party/stb/stb_image.h` | stb_image v2.34 (Sean Barrett) | Public domain / MIT (dual, text at the end of the file) |
| `third_party/nanosvg/nanosvg.h`, `nanosvgrast.h` | NanoSVG (Mikko Mononen) | zlib licence (text at the top of each file) |
| `third_party/fonts/materialdesignicons.ttf` | Material Design Icons 7.4.47 font (Pictogrammers) | Apache-2.0 for the font/icons (MIT for non-font files); full terms in `third_party/fonts/LICENSE-materialdesignicons.txt` |
| `third_party/harfbuzz/src/`, `COPYING` | HarfBuzz 15.2.0 text shaping engine (Behdad Esfahbod and others); see `third_party/harfbuzz/README.darksister` for the source and checksum | "Old MIT" (`third_party/harfbuzz/COPYING`) |
| `third_party/wayland/xdg-shell.xml` | xdg-shell protocol | MIT-style (text in the file header) |
| `third_party/wayland/xdg-decoration-unstable-v1.xml` | xdg-decoration protocol | MIT-style (text in the file header) |
| `third_party/wayland/ext-background-effect-v1.xml` | ext-background-effect protocol | MIT-style (text in the file header) |
| `third_party/wayland/xdg-toplevel-icon-v1.xml` | xdg-toplevel-icon protocol | MIT-style (text in the file header) |
| `third_party/wayland/fractional-scale-v1.xml` | fractional-scale protocol | MIT-style (text in the file header) |
| `third_party/wayland/viewporter.xml` | viewporter protocol | MIT-style (text in the file header) |
| `third_party/wayland/pointer-gestures-unstable-v1.xml` | pointer-gestures protocol | MIT-style (text in the file header) |

The icon font is optional at run time: without it, vector icons drawn by the application still work.
