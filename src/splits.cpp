// SPDX-License-Identifier: MIT
module darksister.splits;
import std;
import darksister.geometry;

namespace darksister::ui {

DropZone dropZoneAt(const Rect& body, float x, float y) {
    const float fx = (x - body.x) / body.w, fy = (y - body.y) / body.h;
    if (fx < 0.28f) return DropZone::Left;
    if (fx > 0.72f) return DropZone::Right;
    if (fy < 0.28f) return DropZone::Top;
    if (fy > 0.72f) return DropZone::Bottom;
    return DropZone::Center;
}

Rect dropZoneRect(const Rect& body, DropZone z, float s) {
    switch (z) {
        case DropZone::Left: return {body.x, body.y, body.w / 2, body.h};
        case DropZone::Right: return {body.x + body.w / 2, body.y, body.w / 2, body.h};
        case DropZone::Top: return {body.x, body.y, body.w, body.h / 2};
        case DropZone::Bottom: return {body.x, body.y + body.h / 2, body.w, body.h / 2};
        case DropZone::Center: return {body.x + 6 * s, body.y + 6 * s, body.w - 12 * s, body.h - 12 * s};
        default: return {};
    }
}

}  // namespace darksister::ui
