// SPDX-License-Identifier: MIT
// darksister.geometry - basic geometry used by the UI framework.
export module darksister.geometry;
import std;

export namespace darksister {

struct Rect {
    float x = 0, y = 0, w = 0, h = 0;
    bool contains(float px, float py) const { return px >= x && px < x + w && py >= y && py < y + h; }
    float right() const { return x + w; }
    float bottom() const { return y + h; }
};

// A rectangle of whole pixels, [x0, x1) x [y0, y1): what changed in a frame, what a renderer should redraw.
struct IRect {
    int x0 = 0, y0 = 0, x1 = 0, y1 = 0;
    bool empty() const { return x1 <= x0 || y1 <= y0; }
    int width() const { return std::max(0, x1 - x0); }
    int height() const { return std::max(0, y1 - y0); }
    long long area() const { return static_cast<long long>(width()) * height(); }
    bool intersects(const IRect& o) const { return x0 < o.x1 && o.x0 < x1 && y0 < o.y1 && o.y0 < y1; }
    IRect intersect(const IRect& o) const { return {std::max(x0, o.x0), std::max(y0, o.y0), std::min(x1, o.x1), std::min(y1, o.y1)}; }
    IRect unite(const IRect& o) const {
        if (empty()) return o;
        if (o.empty()) return *this;
        return {std::min(x0, o.x0), std::min(y0, o.y0), std::max(x1, o.x1), std::max(y1, o.y1)};
    }
    friend bool operator==(const IRect&, const IRect&) = default;
};

// A length in logical pixels as physical pixels at `scale` (1.25, 1.5, ...): rounded to the nearest, which is what Wayland expects for a
// buffer (round(width * scale)). Use it for every size and position that must land on a whole device pixel.
inline int physical(int logical, float scale) { return static_cast<int>(std::lround(static_cast<float>(logical) * scale)); }
inline float physical(float logical, float scale) { return std::round(logical * scale); }

}  // namespace darksister
