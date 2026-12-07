// SPDX-License-Identifier: MIT
// darksister.damage - which part of the window changed between two frames.
//
// The program draws a whole DrawList every frame. DamageTracker compares it with the previous one and says which pixel rectangles
// differ, so a renderer can redraw, and a presenter can send, only those: a blinking caret or a clock costs a few hundred pixels, not
// the window. It is exact for what it reports: everything outside the rectangles is guaranteed to look the same as in the last frame.
export module darksister.damage;
import std;
import darksister.draw;
import darksister.geometry;

export namespace darksister {

struct Damage {
    bool full = false;              // everything changed (the first frame, a new size, a new clear colour, a glass quad was involved)
    std::vector<IRect> rects;       // otherwise: the changed areas, merged and in whole pixels (empty: the frame is identical)
    bool empty() const { return !full && rects.empty(); }
    IRect bounds(int width, int height) const;   // one rectangle that covers it all
};

class DamageTracker {
public:
    // Compares `dl` (a frame of width x height physical pixels, cleared to `clear`) with the one given to the previous call.
    // `maxRects`: how many rectangles to report at most; beyond that the closest ones are merged.
    // `version`: anything else the picture depends on that is not in the list (the glyph atlas generation, the image atlas epoch);
    // when it changes, everything is reported.
    Damage update(const DrawList& dl, Color clear, int width, int height, std::uint64_t version = 0, int maxRects = 8);
    // The next update reports everything (the window was exposed, the atlas was rebuilt, the pixels were lost).
    void invalidate() { valid_ = false; }

private:
    std::vector<Instance> prev_;
    std::vector<DrawList::Seg> prevSegs_;
    Color prevClear_{};
    int prevW_ = 0, prevH_ = 0;
    std::uint64_t prevVersion_ = 0;
    bool valid_ = false;
};

}  // namespace darksister
