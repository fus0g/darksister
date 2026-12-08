// SPDX-License-Identifier: MIT
// darksister.mdview - lays a parsed Markdown document out for a given width: positioned text runs, rectangles and link
// boxes in document coordinates (origin at the top-left of the content). Drawing is a scan over the visible items.
export module darksister.mdview;
import std;
import darksister.draw;
import darksister.font;
import darksister.geometry;
import darksister.markdown;
import darksister.syntax;

export namespace darksister {

struct MdItem {
    enum class T : std::uint8_t { Text, Title, Mono, Rect, Ring, Check, Image } t = T::Rect;   // Check: a tick icon in the box x, y, w; Image: picture `s` in the box
    float x = 0, y = 0, w = 0, h = 0;   // Text / Title / Mono: w is the right clip limit (0 = none); Rect / Ring: the box
    float radius = 0;
    std::string s;
    Color c;
    bool bold = false;   // drawn twice, one pixel apart (the UI font has a single weight)
    int link = -1;       // index into MdLayout::links: the item brightens while that link is hovered
};

struct MdLink {
    Rect r;
    std::string url;
};

struct MdLayout {
    std::vector<MdItem> items;
    std::vector<MdLink> links;
    std::vector<std::pair<std::string, float>> anchors;   // heading slug -> y
    float height = 0;
};

// Natural size of the picture `src` in pixels: {w, h} when it is available, {-1, -1} while it is still loading,
// {0, 0} when it cannot be shown (the alt text is drawn instead).
using MdImageSize = std::function<std::pair<int, int>(const std::string& src)>;

// Colours of a laid-out document. The defaults are a dark theme; `syntax` is indexed by `Tok` (code blocks are highlighted).
struct MdTheme {
    Color text = Color::rgb(0xd1d4da), dim = Color::rgb(0x8a8e98), border = Color::rgb(0x2e3036), accent = Color::rgb(0xb01e23);
    Color lineNum = Color::rgb(0x565962);           // the language label of a code block
    Color heading = Color::rgb(0xe9ebef), strong = Color::rgb(0xf2f3f6), italic = Color::rgb(0xc2a9e8), link = Color::rgb(0x6aa7f5);
    Color code = Color::rgb(0xe7aeb1), codeBg = Color::rgb(0xffffff, 20), blockBg = Color::rgb(0x111317), quote = Color::rgb(0xa2a6b0);
    std::array<Color, 11> syntax = {
        Color::rgb(0xd1d4da), Color::rgb(0xcf8e6d), Color::rgb(0x4ec9b0), Color::rgb(0x6aab73), Color::rgb(0xb5cea8), Color::rgb(0x6c7280),
        Color::rgb(0xc586c0), Color::rgb(0x56a8f5), Color::rgb(0xd1d4da), Color::rgb(0xc77dbb), Color::rgb(0x7fb7ff)};
};

// `width` is the viewport width in pixels, `scale` the UI scale factor. `center` puts a narrow column in the middle.
MdLayout mdLayout(const std::vector<md::Block>& blocks, FontAtlas& font, float width, float scale, const MdTheme& theme,
                  const MdImageSize& imageSize = {}, bool center = true);

}  // namespace darksister
