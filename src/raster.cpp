// SPDX-License-Identifier: MIT
// raster - implementation of module darksister.raster. The per-pixel maths follows shaders/quad.frag and shaders/glass.frag.
module darksister.raster;
import std;

namespace darksister {

namespace {

constexpr float kInv255 = 1.0f / 255.0f;

float clamp01(float v) { return std::clamp(v, 0.0f, 1.0f); }

// Bilinear sample of an R8 atlas at normalised (u, v), clamped at the edges (texel centres at (i + 0.5) / size).
float sampleR8(const std::uint8_t* tex, int size, float u, float v) {
    const float x = u * static_cast<float>(size) - 0.5f, y = v * static_cast<float>(size) - 0.5f;
    const int x0 = static_cast<int>(std::floor(x)), y0 = static_cast<int>(std::floor(y));
    const float fx = x - static_cast<float>(x0), fy = y - static_cast<float>(y0);
    auto t = [&](int xx, int yy) {
        xx = std::clamp(xx, 0, size - 1);
        yy = std::clamp(yy, 0, size - 1);
        return static_cast<float>(tex[static_cast<std::size_t>(yy) * static_cast<std::size_t>(size) + static_cast<std::size_t>(xx)]) * kInv255;
    };
    const float a = t(x0, y0) + (t(x0 + 1, y0) - t(x0, y0)) * fx;
    const float b = t(x0, y0 + 1) + (t(x0 + 1, y0 + 1) - t(x0, y0 + 1)) * fx;
    return a + (b - a) * fy;
}

struct Px { float r = 0, g = 0, b = 0, a = 0; };

// Bilinear sample of the premultiplied RGBA picture atlas.
Px sampleRgba(const std::uint8_t* tex, int size, float u, float v) {
    const float x = u * static_cast<float>(size) - 0.5f, y = v * static_cast<float>(size) - 0.5f;
    const int x0 = static_cast<int>(std::floor(x)), y0 = static_cast<int>(std::floor(y));
    const float fx = x - static_cast<float>(x0), fy = y - static_cast<float>(y0);
    auto t = [&](int xx, int yy) {
        xx = std::clamp(xx, 0, size - 1);
        yy = std::clamp(yy, 0, size - 1);
        const std::uint8_t* p = tex + (static_cast<std::size_t>(yy) * static_cast<std::size_t>(size) + static_cast<std::size_t>(xx)) * 4;
        return Px{p[0] * kInv255, p[1] * kInv255, p[2] * kInv255, p[3] * kInv255};
    };
    auto mix = [](const Px& p, const Px& q, float f) { return Px{p.r + (q.r - p.r) * f, p.g + (q.g - p.g) * f, p.b + (q.b - p.b) * f, p.a + (q.a - p.a) * f}; };
    return mix(mix(t(x0, y0), t(x0 + 1, y0), fx), mix(t(x0, y0 + 1), t(x0 + 1, y0 + 1), fx), fy);
}

// Signed distance to a rounded box (hw, hh: half size; r: corner radius) from a point `lx, ly` relative to its centre.
float boxDistance(float lx, float ly, float hw, float hh, float radius) {
    const float r = std::min(std::abs(radius), std::min(hw, hh));
    const float qx = std::abs(lx) - (hw - r), qy = std::abs(ly) - (hh - r);
    if (qx <= 0.0f && qy <= 0.0f) return std::max(qx, qy) - r;   // well inside: no square root needed (most pixels of a big panel)
    const float ox = std::max(qx, 0.0f), oy = std::max(qy, 0.0f);
    return std::sqrt(ox * ox + oy * oy) + std::min(std::max(qx, qy), 0.0f) - r;
}

// One box blur pass over a w * h float image of 4 channels (running sums, clamped at the edges), horizontal or vertical.
void boxBlur(std::vector<float>& img, std::vector<float>& tmp, int w, int h, int radius, bool horizontal) {
    tmp.resize(img.size());
    const int len = horizontal ? w : h, lines = horizontal ? h : w;
    const float norm = 1.0f / static_cast<float>(2 * radius + 1);
    auto at = [&](int line, int i, int c) -> float& {
        const std::size_t px = horizontal ? static_cast<std::size_t>(line) * static_cast<std::size_t>(w) + static_cast<std::size_t>(i)
                                          : static_cast<std::size_t>(i) * static_cast<std::size_t>(w) + static_cast<std::size_t>(line);
        return img[px * 4 + static_cast<std::size_t>(c)];
    };
    for (int line = 0; line < lines; ++line) {
        for (int c = 0; c < 4; ++c) {
            float sum = 0;
            for (int i = -radius; i <= radius; ++i) sum += at(line, std::clamp(i, 0, len - 1), c);
            for (int i = 0; i < len; ++i) {
                const std::size_t px = horizontal ? static_cast<std::size_t>(line) * static_cast<std::size_t>(w) + static_cast<std::size_t>(i)
                                                  : static_cast<std::size_t>(i) * static_cast<std::size_t>(w) + static_cast<std::size_t>(line);
                tmp[px * 4 + static_cast<std::size_t>(c)] = sum * norm;
                sum += at(line, std::clamp(i + radius + 1, 0, len - 1), c) - at(line, std::clamp(i - radius, 0, len - 1), c);
            }
        }
    }
    img.swap(tmp);
}

}  // namespace

void SoftRenderer::render(const DrawList& dl, const FontAtlas& font, Color clear, bool translucent, int width, int height,
                          std::vector<std::uint8_t>& out) {
    renderClip(dl, font, clear, translucent, std::max(width, 0), std::max(height, 0), out, {0, 0, std::max(width, 0), std::max(height, 0)});
}

void SoftRenderer::renderRegions(const DrawList& dl, const FontAtlas& font, Color clear, bool translucent, int width, int height,
                                 std::vector<std::uint8_t>& out, std::span<const IRect> clips) {
    width = std::max(width, 0);
    height = std::max(height, 0);
    const bool glass = std::ranges::any_of(dl.segs(), [](const auto& s) { return s.mode == DrawList::Mode::Glass; });
    if (glass || fbW_ != width || fbH_ != height || out.size() != static_cast<std::size_t>(width) * static_cast<std::size_t>(height) * 4) {
        renderClip(dl, font, clear, translucent, width, height, out, {0, 0, width, height});
        return;
    }
    for (const IRect& c : clips) {
        const IRect r = c.intersect({0, 0, width, height});
        if (!r.empty()) renderClip(dl, font, clear, translucent, width, height, out, r);
    }
}

void SoftRenderer::renderClip(const DrawList& dl, const FontAtlas& font, Color clear, bool translucent, int width, int height,
                              std::vector<std::uint8_t>& out, IRect clip) {
    const std::size_t pixels = static_cast<std::size_t>(width) * static_cast<std::size_t>(height);
    const float ca = translucent ? static_cast<float>(clear.a) * kInv255 : 1.0f;
    if (fbW_ != width || fbH_ != height || fb_.size() != pixels * 4) { clip = {0, 0, width, height}; fb_.assign(pixels * 4, 0.0f); fbW_ = width; fbH_ = height; }
    for (int y = clip.y0; y < clip.y1; ++y)   // clear the part being redrawn (the rest keeps the last frame)
        for (int x = clip.x0; x < clip.x1; ++x) {
            float* d = &fb_[(static_cast<std::size_t>(y) * static_cast<std::size_t>(width) + static_cast<std::size_t>(x)) * 4];
            d[0] = static_cast<float>(clear.r) * kInv255 * ca;
            d[1] = static_cast<float>(clear.g) * kInv255 * ca;
            d[2] = static_cast<float>(clear.b) * kInv255 * ca;
            d[3] = ca;
        }

    const std::uint8_t* glyphs = font.pixels();   // null until the atlas has been sized: then only the white block (plain rectangles) exists
    auto coverageAt = [&](float u, float v) {
        if (glyphs) return sampleR8(glyphs, FontAtlas::Size, u, v);
        return u * static_cast<float>(FontAtlas::Size) < 4.0f && v * static_cast<float>(FontAtlas::Size) < 4.0f ? 1.0f : 0.0f;
    };
    const std::uint8_t* pictures = pics_ && !pics_->empty() ? pics_->pixels() : nullptr;
    const auto items = dl.items();
    const auto segs = dl.segs();
    bool sceneCopied = false;

    // Walk the draw list in runs of one mode, the way the GPU renderer does.
    std::size_t at = 0, segIdx = 0;
    DrawList::Mode mode = DrawList::Mode::Normal;
    auto drawRun = [&](std::size_t from, std::size_t to, DrawList::Mode m) {
        if (m == DrawList::Mode::Glass && !sceneCopied) {
            // Glass blurs the frame as it is when the first glass quad starts. Only the part under the glass quads is blurred.
            scene_ = fb_;
            sceneCopied = true;
            int x0 = width, y0 = height, x1 = 0, y1 = 0;
            for (std::size_t i = from; i < items.size(); ++i) {
                const Instance& q = items[i];
                x0 = std::min(x0, static_cast<int>(std::floor(q.x))); y0 = std::min(y0, static_cast<int>(std::floor(q.y)));
                x1 = std::max(x1, static_cast<int>(std::ceil(q.x + q.w))); y1 = std::max(y1, static_cast<int>(std::ceil(q.y + q.h)));
            }
            constexpr int kRadius = 20, kPasses = 3, kReach = kRadius * kPasses;   // about a Gaussian of sigma 20 px, like the shader
            const int bx0 = std::max(0, x0 - kReach), by0 = std::max(0, y0 - kReach), bx1 = std::min(width, x1 + kReach), by1 = std::min(height, y1 + kReach);
            const int bw = bx1 - bx0, bh = by1 - by0;
            blur_.assign(pixels * 4, 0.0f);
            if (bw > 0 && bh > 0) {
                std::vector<float> sub(static_cast<std::size_t>(bw) * static_cast<std::size_t>(bh) * 4);
                for (int y = 0; y < bh; ++y)
                    for (int x = 0; x < bw; ++x)
                        for (int c = 0; c < 4; ++c)
                            sub[(static_cast<std::size_t>(y) * static_cast<std::size_t>(bw) + static_cast<std::size_t>(x)) * 4 + static_cast<std::size_t>(c)] =
                                scene_[(static_cast<std::size_t>(by0 + y) * static_cast<std::size_t>(width) + static_cast<std::size_t>(bx0 + x)) * 4 + static_cast<std::size_t>(c)];
                for (int pass = 0; pass < kPasses; ++pass) { boxBlur(sub, tmp_, bw, bh, kRadius, true); boxBlur(sub, tmp_, bw, bh, kRadius, false); }
                for (int y = 0; y < bh; ++y)
                    for (int x = 0; x < bw; ++x)
                        for (int c = 0; c < 4; ++c)
                            blur_[(static_cast<std::size_t>(by0 + y) * static_cast<std::size_t>(width) + static_cast<std::size_t>(bx0 + x)) * 4 + static_cast<std::size_t>(c)] =
                                sub[(static_cast<std::size_t>(y) * static_cast<std::size_t>(bw) + static_cast<std::size_t>(x)) * 4 + static_cast<std::size_t>(c)];
            }
        }
        for (std::size_t i = from; i < to; ++i) {
            const Instance& q = items[i];
            const float cr = static_cast<float>(q.rgba & 0xFF) * kInv255, cg = static_cast<float>((q.rgba >> 8) & 0xFF) * kInv255,
                        cb = static_cast<float>((q.rgba >> 16) & 0xFF) * kInv255, cA = static_cast<float>((q.rgba >> 24) & 0xFF) * kInv255;
            const bool image = q.radius >= 5000.0f, ring = q.radius >= 1000.0f && !image;
            const float radius = image ? q.radius - 5000.0f : (ring ? q.radius - 1000.0f : q.radius);
            const float ringWidth = ring ? q.u1 : 0.0f;   // a ring keeps its width in the third uv slot
            const float hw = q.w * 0.5f, hh = q.h * 0.5f, cx = q.x + hw, cy = q.y + hh;
            const bool constantUv = ring || (q.u0 == q.u1 && q.v0 == q.v1);
            const int px0 = std::max(clip.x0, static_cast<int>(std::ceil(q.x - 0.5f))), px1 = std::min(clip.x1, static_cast<int>(std::ceil(q.x + q.w - 0.5f)));
            const int py0 = std::max(clip.y0, static_cast<int>(std::ceil(q.y - 0.5f))), py1 = std::min(clip.y1, static_cast<int>(std::ceil(q.y + q.h - 0.5f)));
            if (px0 >= px1 || py0 >= py1) continue;   // outside what is being redrawn
            const bool plain = !image && m != DrawList::Mode::Glass;                       // a rectangle, ring or glyph
            const float constCov = plain && constantUv ? coverageAt(q.u0, q.v0) : 0.0f;    // plain rectangles sample one atlas pixel, once
            const bool solid = plain && !ring && constantUv && radius >= 0.0f;            // one coverage value, a rounded box at most
            const float solidCov = constCov;
            const float rEff = std::min(std::abs(radius), std::min(hw, hh));
            const bool spans = solid && (radius == 0.0f || rEff >= 1.0f);                  // its inside is flat colour: no per-pixel maths there
            // Corner masks (negative radius: everything but the rounded box) and outlines are empty inside. Skipping that inside is
            // what makes them cheap: a mask is as big as the panel it trims.
            const bool maskQuad = plain && constantUv && radius < 0.0f && rEff >= 1.0f;
            const bool ringQuad = plain && ring && radius > 0.0f;
            const float hollowInset = ringQuad ? ringWidth + 1.0f : 1.0f;                // how far from the edge the empty inside starts
            // A glyph quad whose texels line up one to one with the pixels is a plain copy of the atlas.
            bool direct = false;
            int dtx = 0, dty = 0;
            if (plain && !constantUv && glyphs && radius == 0.0f) {
                const float ox = q.u0 * static_cast<float>(FontAtlas::Size) - q.x, oy = q.v0 * static_cast<float>(FontAtlas::Size) - q.y;
                const float sx = (q.u1 - q.u0) * static_cast<float>(FontAtlas::Size) / q.w, sy = (q.v1 - q.v0) * static_cast<float>(FontAtlas::Size) / q.h;
                direct = std::abs(sx - 1.0f) < 1e-3f && std::abs(sy - 1.0f) < 1e-3f && std::abs(ox - std::round(ox)) < 1e-3f && std::abs(oy - std::round(oy)) < 1e-3f;
                dtx = static_cast<int>(std::lround(ox)); dty = static_cast<int>(std::lround(oy));
            }
            auto put = [&](int px, int py, float sr, float sg, float sb, float sa) {
                float* d = &fb_[(static_cast<std::size_t>(py) * static_cast<std::size_t>(width) + static_cast<std::size_t>(px)) * 4];
                d[0] = sr * sa + d[0] * (1.0f - sa);
                d[1] = sg * sa + d[1] * (1.0f - sa);
                d[2] = sb * sa + d[2] * (1.0f - sa);
                // Erase blends the alpha towards the window's opacity; the others accumulate it like any "over" blend.
                d[3] = (m == DrawList::Mode::Erase ? ca * sa : sa) + d[3] * (1.0f - sa);
            };
            auto shade = [&](int px, int py) {   // the general case, one pixel: the maths of the shaders
                const float fx = static_cast<float>(px) + 0.5f, fy = static_cast<float>(py) + 0.5f;
                const float lx = fx - cx, ly = fy - cy;
                float sr, sg, sb, sa;
                if (m == DrawList::Mode::Glass) {
                    const float d = boxDistance(lx, ly, hw, hh, radius);
                    const float cov = clamp01(0.5f - d);
                    if (cov <= 0.0f) return;
                    const std::size_t o = (static_cast<std::size_t>(py) * static_cast<std::size_t>(width) + static_cast<std::size_t>(px)) * 4;
                    sr = cr * cA + blur_[o + 0] * (1.0f - cA);
                    sg = cg * cA + blur_[o + 1] * (1.0f - cA);
                    sb = cb * cA + blur_[o + 2] * (1.0f - cA);
                    sa = cov;
                } else if (image) {
                    const float u = q.u0 + (q.u1 - q.u0) * ((fx - q.x) / q.w), v = q.v0 + (q.v1 - q.v0) * ((fy - q.y) / q.h);
                    const Px t = pictures ? sampleRgba(pictures, ImageAtlas::Size, u, v) : Px{};
                    float cov = 1.0f;
                    if (radius > 0.0f) cov = clamp01(0.5f - boxDistance(lx, ly, hw, hh, radius));
                    const float inv = t.a > 0.0f ? 1.0f / t.a : 0.0f;   // the atlas holds premultiplied colour; blending is straight alpha
                    sr = t.r * inv * cr; sg = t.g * inv * cg; sb = t.b * inv * cb; sa = t.a * cA * cov;
                } else {
                    float cov;
                    if (constantUv) cov = constCov;
                    else if (direct) {
                        const int tx = std::clamp(dtx + px, 0, FontAtlas::Size - 1), ty = std::clamp(dty + py, 0, FontAtlas::Size - 1);
                        cov = static_cast<float>(glyphs[static_cast<std::size_t>(ty) * FontAtlas::Size + static_cast<std::size_t>(tx)]) * kInv255;
                    } else cov = coverageAt(q.u0 + (q.u1 - q.u0) * ((fx - q.x) / q.w), q.v0 + (q.v1 - q.v0) * ((fy - q.y) / q.h));
                    if (radius != 0.0f) {
                        const float d = boxDistance(lx, ly, hw, hh, radius);
                        const float inside = clamp01(0.5f - d);
                        cov *= radius > 0.0f ? inside : 1.0f - inside;
                        if (ring) cov = std::max(cov - clamp01(0.5f - (d + ringWidth)), 0.0f);
                    }
                    sr = cr; sg = cg; sb = cb; sa = cA * cov;
                }
                if (sa > 0.0f) put(px, py, sr, sg, sb, sa);
            };
            for (int py = py0; py < py1; ++py) {
                int xa = px0, xb = px0;   // [xa, xb): pixels whose coverage is exactly the flat colour's
                if (spans) {
                    const float ly = static_cast<float>(py) + 0.5f - cy;
                    if (radius == 0.0f) { xa = px0; xb = px1; }
                    else if (std::abs(ly) <= hh - rEff) {   // the straight middle band: only the left and right edge pixels need the shape
                        xa = std::max(px0, static_cast<int>(std::ceil(cx - hw + 1.0f - 0.5f)));
                        xb = std::min(px1, static_cast<int>(std::floor(cx + hw - 1.0f - 0.5f)) + 1);
                        if (xb < xa) xb = xa;
                    }
                }
                if (maskQuad || ringQuad) {   // draw only the edge pixels of the rows that have an empty inside
                    const float ly = static_cast<float>(py) + 0.5f - cy;
                    const float band = ringQuad ? hh - rEff - hollowInset : hh - rEff;       // rows this far from the top and bottom
                    if (std::abs(ly) <= band) {
                        const int ia = std::max(px0, static_cast<int>(std::ceil(cx - hw + hollowInset - 0.5f)));
                        const int ib = std::min(px1, static_cast<int>(std::floor(cx + hw - hollowInset - 0.5f)) + 1);
                        if (ib > ia) {
                            for (int px = px0; px < ia; ++px) shade(px, py);
                            for (int px = ib; px < px1; ++px) shade(px, py);
                            continue;
                        }
                    }
                    for (int px = px0; px < px1; ++px) shade(px, py);
                    continue;
                }
                if (xb > xa) {
                    const float sa = cA * solidCov;
                    if (sa > 0.0f) {
                        for (int px = px0; px < xa; ++px) shade(px, py);
                        for (int px = xa; px < xb; ++px) put(px, py, cr, cg, cb, sa);
                        for (int px = xb; px < px1; ++px) shade(px, py);
                    }
                } else {
                    for (int px = px0; px < px1; ++px) shade(px, py);
                }
            }
        }
    };
    for (; segIdx < segs.size(); ++segIdx) {
        const std::size_t to = std::min<std::size_t>(segs[segIdx].at, items.size());
        if (to > at) drawRun(at, to, mode);
        at = std::max(at, to);
        mode = segs[segIdx].mode;
    }
    if (items.size() > at) drawRun(at, items.size(), mode);

    out.resize(pixels * 4);
    for (int y = clip.y0; y < clip.y1; ++y) {
        const std::size_t from = (static_cast<std::size_t>(y) * static_cast<std::size_t>(width) + static_cast<std::size_t>(clip.x0)) * 4;
        const std::size_t to = (static_cast<std::size_t>(y) * static_cast<std::size_t>(width) + static_cast<std::size_t>(clip.x1)) * 4;
        for (std::size_t i = from; i < to; ++i) out[i] = static_cast<std::uint8_t>(clamp01(fb_[i]) * 255.0f + 0.5f);
    }
}

}  // namespace darksister
