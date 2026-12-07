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

// A length in logical pixels as physical pixels at `scale` (1.25, 1.5, ...): rounded to the nearest, which is what Wayland expects for a
// buffer (round(width * scale)). Use it for every size and position that must land on a whole device pixel.
inline int physical(int logical, float scale) { return static_cast<int>(std::lround(static_cast<float>(logical) * scale)); }
inline float physical(float logical, float scale) { return std::round(logical * scale); }

}  // namespace darksister
