// SPDX-License-Identifier: MIT
// darksister.path - vector paths: lines, quadratic and cubic curves, rounded shapes, filled (non-zero or even-odd) or stroked with
// widths, caps and joins. A path is rasterised to an anti-aliased coverage mask (exact horizontal coverage, 16 sub-scanlines); the
// mask is then drawn like a glyph, so the GPU renderer and the CPU renderer show the same pixels. See DrawList::fillPath / strokePath.
export module darksister.path;
import std;

export namespace darksister {

struct Point { float x = 0, y = 0; };

enum class FillRule { NonZero, EvenOdd };
enum class LineCap { Butt, Square, Round };
enum class LineJoin { Miter, Bevel, Round };

struct StrokeStyle {
    float width = 1;
    LineCap cap = LineCap::Butt;
    LineJoin join = LineJoin::Miter;
    float miterLimit = 4;   // a miter longer than this many half-widths becomes a bevel
};

class Path {
public:
    enum class Verb : std::uint8_t { Move, Line, Quad, Cubic, Close };

    Path& moveTo(float x, float y);
    Path& lineTo(float x, float y);
    Path& quadTo(float cx, float cy, float x, float y);
    Path& cubicTo(float c1x, float c1y, float c2x, float c2y, float x, float y);
    Path& close();

    // Whole shapes (each is a closed sub-path).
    Path& rect(float x, float y, float w, float h);
    Path& roundRect(float x, float y, float w, float h, float radius);
    Path& ellipse(float cx, float cy, float rx, float ry);
    Path& polygon(std::span<const Point> points);   // closed

    bool empty() const { return verbs_.empty(); }
    const std::vector<Verb>& verbs() const { return verbs_; }
    const std::vector<Point>& points() const { return pts_; }
    std::uint64_t hash() const;   // identifies the shape (for caching)

private:
    std::vector<Verb> verbs_;
    std::vector<Point> pts_;
};

// A sub-path as straight segments.
struct Contour {
    std::vector<Point> pts;
    bool closed = false;
};

// Curves are flattened until no point is further than `tolerance` pixels from the true curve.
std::vector<Contour> flatten(const Path& path, float tolerance = 0.1f);

// An anti-aliased coverage mask: `px` is width * height bytes; (x, y) is where its top-left pixel sits relative to the path's origin.
struct Mask {
    int x = 0, y = 0, width = 0, height = 0;
    std::vector<std::uint8_t> px;
    bool empty() const { return width <= 0 || height <= 0; }
};

// The path filled / stroked, translated by (dx, dy) first (a fractional offset places it between pixels). Empty when it covers nothing
// or would be larger than `maxSide` pixels in either direction.
Mask rasterizeFill(const Path& path, FillRule rule, float dx = 0, float dy = 0, int maxSide = 2000);
Mask rasterizeStroke(const Path& path, const StrokeStyle& style, float dx = 0, float dy = 0, int maxSide = 2000);

}  // namespace darksister
