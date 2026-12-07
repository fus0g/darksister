// SPDX-License-Identifier: MIT
// darksister.raster - the CPU renderer: draws a DrawList into an RGBA pixel buffer with the same meaning the Vulkan pipeline gives
// it (rectangles, rounded corners, rings, glyphs from the font atlas, pictures from the image atlas, and the Erase and Glass
// modes). It exists for three reasons: the fallback when there is no usable Vulkan driver (a VM, an old GPU), exact and
// GPU-free tests of what a frame looks like, and screenshots on machines without a display.
export module darksister.raster;
import std;
import darksister.draw;
import darksister.font;
import darksister.geometry;
import darksister.image;

export namespace darksister {

class SoftRenderer {
public:
    // The picture atlas that image quads sample (the one the GPU renderer would upload); may be null when there are no pictures.
    void setPictures(ImageAtlas* atlas) { pics_ = atlas; }

    // Renders `dl` into `out` as width * height RGBA8 pixels, rows top to bottom. `translucent`: the window is composited with
    // alpha, so `clear.a` is the window's opacity and the colour channels are premultiplied by it (what the compositor expects);
    // otherwise every pixel is opaque. Rendering is deterministic: the same input gives the same bytes.
    void render(const DrawList& dl, const FontAtlas& font, Color clear, bool translucent, int width, int height,
                std::vector<std::uint8_t>& out);

    // The same, but only inside `clips` (physical pixels): `out` must hold the previous frame (same size) and everything outside the
    // rectangles is left as it is. Use it with the rectangles of a DamageTracker. Falls back to a whole frame when `out` has another size
    // or the list uses glass (which blurs the area around it).
    void renderRegions(const DrawList& dl, const FontAtlas& font, Color clear, bool translucent, int width, int height,
                       std::vector<std::uint8_t>& out, std::span<const IRect> clips);

private:
    void renderClip(const DrawList& dl, const FontAtlas& font, Color clear, bool translucent, int width, int height,
                    std::vector<std::uint8_t>& out, IRect clip);
    ImageAtlas* pics_ = nullptr;
    int fbW_ = 0, fbH_ = 0;   // the size fb_ holds a frame of
    std::vector<float> fb_, scene_, blur_, tmp_;   // the frame, a copy of it for glass, and the blurred copy (premultiplied RGBA floats)
};

}  // namespace darksister
