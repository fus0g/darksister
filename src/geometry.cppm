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

}  // namespace darksister
