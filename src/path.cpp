// SPDX-License-Identifier: MIT
// path - implementation of module darksister.path.
module darksister.path;
import std;

namespace darksister {

Path& Path::moveTo(float x, float y) { verbs_.push_back(Verb::Move); pts_.push_back({x, y}); return *this; }
Path& Path::lineTo(float x, float y) { verbs_.push_back(Verb::Line); pts_.push_back({x, y}); return *this; }
Path& Path::quadTo(float cx, float cy, float x, float y) { verbs_.push_back(Verb::Quad); pts_.push_back({cx, cy}); pts_.push_back({x, y}); return *this; }
Path& Path::cubicTo(float c1x, float c1y, float c2x, float c2y, float x, float y) {
    verbs_.push_back(Verb::Cubic);
    pts_.push_back({c1x, c1y}); pts_.push_back({c2x, c2y}); pts_.push_back({x, y});
    return *this;
}
Path& Path::close() { verbs_.push_back(Verb::Close); return *this; }

Path& Path::rect(float x, float y, float w, float h) { return moveTo(x, y).lineTo(x + w, y).lineTo(x + w, y + h).lineTo(x, y + h).close(); }

Path& Path::roundRect(float x, float y, float w, float h, float r) {
    r = std::clamp(r, 0.0f, std::min(w, h) / 2);
    if (r <= 0) return rect(x, y, w, h);
    const float k = r * (1.0f - 0.5522847498f);   // distance of a quarter circle's control points from the corner
    moveTo(x + r, y).lineTo(x + w - r, y).cubicTo(x + w - k, y, x + w, y + k, x + w, y + r);
    lineTo(x + w, y + h - r).cubicTo(x + w, y + h - k, x + w - k, y + h, x + w - r, y + h);
    lineTo(x + r, y + h).cubicTo(x + k, y + h, x, y + h - k, x, y + h - r);
    lineTo(x, y + r).cubicTo(x, y + k, x + k, y, x + r, y);
    return close();
}

Path& Path::ellipse(float cx, float cy, float rx, float ry) {
    constexpr float k = 0.5522847498f;
    moveTo(cx + rx, cy);
    cubicTo(cx + rx, cy + ry * k, cx + rx * k, cy + ry, cx, cy + ry);
    cubicTo(cx - rx * k, cy + ry, cx - rx, cy + ry * k, cx - rx, cy);
    cubicTo(cx - rx, cy - ry * k, cx - rx * k, cy - ry, cx, cy - ry);
    cubicTo(cx + rx * k, cy - ry, cx + rx, cy - ry * k, cx + rx, cy);
    return close();
}

Path& Path::polygon(std::span<const Point> points) {
    for (std::size_t i = 0; i < points.size(); ++i) { if (i == 0) moveTo(points[i].x, points[i].y); else lineTo(points[i].x, points[i].y); }
    return points.empty() ? *this : close();
}

std::uint64_t Path::hash() const {
    std::uint64_t h = 1469598103934665603ull;   // FNV-1a over the verbs and the bits of the coordinates
    auto mix = [&](std::uint64_t v) { h ^= v; h *= 1099511628211ull; };
    for (Verb v : verbs_) mix(static_cast<std::uint64_t>(v) + 1);
    for (const Point& p : pts_) { mix(std::bit_cast<std::uint32_t>(p.x)); mix(std::bit_cast<std::uint32_t>(p.y)); }
    return h;
}

namespace {

float dist(Point a, Point b) { return std::hypot(b.x - a.x, b.y - a.y); }

void addQuad(std::vector<Point>& out, Point p0, Point p1, Point p2, float tol) {
    const float dd = std::hypot(p0.x - 2 * p1.x + p2.x, p0.y - 2 * p1.y + p2.y);
    const int n = std::clamp(static_cast<int>(std::ceil(std::sqrt(dd / (4 * tol)))), 1, 128);
    for (int i = 1; i <= n; ++i) {
        const float t = static_cast<float>(i) / static_cast<float>(n), u = 1 - t;
        out.push_back({u * u * p0.x + 2 * u * t * p1.x + t * t * p2.x, u * u * p0.y + 2 * u * t * p1.y + t * t * p2.y});
    }
}

void addCubic(std::vector<Point>& out, Point p0, Point p1, Point p2, Point p3, float tol) {
    const float d1 = std::hypot(p0.x - 2 * p1.x + p2.x, p0.y - 2 * p1.y + p2.y), d2 = std::hypot(p1.x - 2 * p2.x + p3.x, p1.y - 2 * p2.y + p3.y);
    const int n = std::clamp(static_cast<int>(std::ceil(std::sqrt(3 * std::max(d1, d2) / (4 * tol)))), 1, 128);
    for (int i = 1; i <= n; ++i) {
        const float t = static_cast<float>(i) / static_cast<float>(n), u = 1 - t;
        const float a = u * u * u, b = 3 * u * u * t, c = 3 * u * t * t, d = t * t * t;
        out.push_back({a * p0.x + b * p1.x + c * p2.x + d * p3.x, a * p0.y + b * p1.y + c * p2.y + d * p3.y});
    }
}

float signedArea(const std::vector<Point>& p) {
    float a = 0;
    for (std::size_t i = 0; i < p.size(); ++i) { const Point& q = p[i]; const Point& r = p[(i + 1) % p.size()]; a += q.x * r.y - r.x * q.y; }
    return a / 2;
}

// A closed polygon with positive area (so that polygons which overlap add up under the non-zero rule).
std::vector<Point> positive(std::vector<Point> p) {
    if (signedArea(p) < 0) std::ranges::reverse(p);
    return p;
}

std::vector<Point> circlePolygon(Point c, float r, float tol) {
    const int n = std::clamp(static_cast<int>(std::ceil(std::numbers::pi_v<float> / std::acos(std::clamp(1 - tol / std::max(r, tol), -1.0f, 0.999f)))), 8, 64);
    std::vector<Point> out;
    for (int i = 0; i < n; ++i) { const float a = 2 * std::numbers::pi_v<float> * static_cast<float>(i) / static_cast<float>(n); out.push_back({c.x + r * std::cos(a), c.y + r * std::sin(a)}); }
    return out;
}

// The outline of a stroked polyline as polygons whose union (non-zero fill) is the stroke.
std::vector<std::vector<Point>> strokePolygons(const std::vector<Contour>& contours, const StrokeStyle& st, float tol) {
    std::vector<std::vector<Point>> polys;
    const float hw = st.width / 2;
    if (hw <= 0) return polys;
    for (const Contour& c : contours) {
        std::vector<Point> p;
        for (const Point& q : c.pts) if (p.empty() || dist(p.back(), q) > 1e-4f) p.push_back(q);
        if (c.closed && p.size() > 1 && dist(p.front(), p.back()) < 1e-4f) p.pop_back();
        if (p.size() == 1) {   // a dot: a cap-shaped blob
            if (st.cap == LineCap::Round) polys.push_back(circlePolygon(p[0], hw, tol));
            else if (st.cap == LineCap::Square) polys.push_back(positive({{p[0].x - hw, p[0].y - hw}, {p[0].x + hw, p[0].y - hw}, {p[0].x + hw, p[0].y + hw}, {p[0].x - hw, p[0].y + hw}}));
            continue;
        }
        if (p.size() < 2) continue;
        const std::size_t n = p.size(), segs = c.closed ? n : n - 1;
        auto dir = [&](std::size_t i) { const Point a = p[i], b = p[(i + 1) % n]; const float l = dist(a, b); return Point{(b.x - a.x) / l, (b.y - a.y) / l}; };
        for (std::size_t i = 0; i < segs; ++i) {
            const Point a = p[i], b = p[(i + 1) % n], d = dir(i), nrm{-d.y * hw, d.x * hw};
            Point a2 = a, b2 = b;
            if (!c.closed && st.cap == LineCap::Square) {
                if (i == 0) { a2.x -= d.x * hw; a2.y -= d.y * hw; }
                if (i == segs - 1) { b2.x += d.x * hw; b2.y += d.y * hw; }
            }
            polys.push_back(positive({{a2.x + nrm.x, a2.y + nrm.y}, {b2.x + nrm.x, b2.y + nrm.y}, {b2.x - nrm.x, b2.y - nrm.y}, {a2.x - nrm.x, a2.y - nrm.y}}));
        }
        // joins at the inner vertices (and at the closing vertex of a closed contour)
        for (std::size_t i = c.closed ? 0 : 1; i < (c.closed ? n : n - 1); ++i) {
            const Point v = p[i], d0 = dir((i + n - 1) % n), d1 = dir(i);
            const float cross = d0.x * d1.y - d0.y * d1.x, dotp = d0.x * d1.x + d0.y * d1.y;
            if (std::abs(cross) < 1e-5f && dotp > 0) continue;   // straight on: no join needed
            if (st.join == LineJoin::Round) { polys.push_back(circlePolygon(v, hw, tol)); continue; }
            const float side = cross > 0 ? -1.0f : 1.0f;   // the outer side of the turn
            const Point a{v.x + side * -d0.y * hw, v.y + side * d0.x * hw}, b{v.x + side * -d1.y * hw, v.y + side * d1.x * hw};
            std::vector<Point> tri = {v, a, b};
            if (st.join == LineJoin::Miter) {
                const float cosHalf = std::sqrt(std::max(0.0f, (1 + dotp) / 2));   // cos of half the turn angle
                if (cosHalf > 1e-4f && 1 / cosHalf <= st.miterLimit) {
                    const Point m{a.x + b.x - 2 * v.x, a.y + b.y - 2 * v.y};
                    const float ml = std::hypot(m.x, m.y);
                    if (ml > 1e-5f) { const float len = hw / cosHalf; tri = {v, a, {v.x + m.x / ml * len, v.y + m.y / ml * len}, b}; }
                }
            }
            polys.push_back(positive(tri));
        }
        if (!c.closed && st.cap == LineCap::Round) { polys.push_back(circlePolygon(p.front(), hw, tol)); polys.push_back(circlePolygon(p.back(), hw, tol)); }
    }
    return polys;
}

// Rasterises closed polygons under `rule` into a mask, translated by (dx, dy). 16 sub-scanlines per pixel row; horizontal coverage is exact.
Mask rasterize(const std::vector<std::vector<Point>>& polys, FillRule rule, float dx, float dy, int maxSide) {
    float minX = 1e30f, minY = 1e30f, maxX = -1e30f, maxY = -1e30f;
    for (const auto& poly : polys) for (const Point& q : poly) { minX = std::min(minX, q.x + dx); minY = std::min(minY, q.y + dy); maxX = std::max(maxX, q.x + dx); maxY = std::max(maxY, q.y + dy); }
    Mask m;
    if (minX > maxX) return m;
    m.x = static_cast<int>(std::floor(minX)) - 1; m.y = static_cast<int>(std::floor(minY)) - 1;
    m.width = static_cast<int>(std::ceil(maxX)) + 1 - m.x + 1; m.height = static_cast<int>(std::ceil(maxY)) + 1 - m.y + 1;
    if (m.width <= 0 || m.height <= 0 || m.width > maxSide || m.height > maxSide) return Mask{};
    constexpr int kSub = 16;
    struct Edge { float x0, y0, x1, y1; int dir; };
    std::vector<Edge> edges;
    for (const auto& poly : polys)
        for (std::size_t i = 0; i < poly.size(); ++i) {
            Point a = poly[i], b = poly[(i + 1) % poly.size()];
            a.x += dx - static_cast<float>(m.x); a.y += dy - static_cast<float>(m.y); b.x += dx - static_cast<float>(m.x); b.y += dy - static_cast<float>(m.y);
            if (a.y == b.y) continue;
            edges.push_back(a.y < b.y ? Edge{a.x, a.y, b.x, b.y, 1} : Edge{b.x, b.y, a.x, a.y, -1});
        }
    std::ranges::sort(edges, {}, &Edge::y0);
    m.px.assign(static_cast<std::size_t>(m.width) * static_cast<std::size_t>(m.height), 0);
    std::vector<float> acc(static_cast<std::size_t>(m.width));
    std::vector<std::pair<float, int>> xs;
    std::size_t firstActive = 0;
    for (int row = 0; row < m.height; ++row) {
        std::ranges::fill(acc, 0.0f);
        bool any = false;
        for (int s = 0; s < kSub; ++s) {
            const float y = static_cast<float>(row) + (static_cast<float>(s) + 0.5f) / kSub;
            xs.clear();
            while (firstActive < edges.size() && edges[firstActive].y1 <= y && edges[firstActive].y0 <= y) ++firstActive;   // edges that ended above never matter again
            for (std::size_t e = firstActive; e < edges.size() && edges[e].y0 <= y; ++e)
                if (edges[e].y1 > y) xs.emplace_back(edges[e].x0 + (y - edges[e].y0) * (edges[e].x1 - edges[e].x0) / (edges[e].y1 - edges[e].y0), edges[e].dir);
            if (xs.empty()) continue;
            std::ranges::sort(xs);
            int wind = 0;
            for (std::size_t k = 0; k + 1 < xs.size(); ++k) {
                wind += xs[k].second;
                const bool inside = rule == FillRule::NonZero ? wind != 0 : (k % 2 == 0);
                if (!inside) continue;
                const float xa = std::clamp(xs[k].first, 0.0f, static_cast<float>(m.width)), xb = std::clamp(xs[k + 1].first, 0.0f, static_cast<float>(m.width));
                if (xb <= xa) continue;
                any = true;
                const int ia = static_cast<int>(xa), ib = static_cast<int>(xb);
                if (ia == ib) { acc[static_cast<std::size_t>(ia)] += (xb - xa) / kSub; continue; }
                acc[static_cast<std::size_t>(ia)] += (static_cast<float>(ia + 1) - xa) / kSub;
                for (int x = ia + 1; x < ib; ++x) acc[static_cast<std::size_t>(x)] += 1.0f / kSub;
                if (ib < m.width) acc[static_cast<std::size_t>(ib)] += (xb - static_cast<float>(ib)) / kSub;
            }
        }
        if (!any) continue;
        std::uint8_t* out = &m.px[static_cast<std::size_t>(row) * static_cast<std::size_t>(m.width)];
        for (int x = 0; x < m.width; ++x) out[x] = static_cast<std::uint8_t>(std::clamp(acc[static_cast<std::size_t>(x)], 0.0f, 1.0f) * 255.0f + 0.5f);
    }
    return m;
}

}  // namespace

std::vector<Contour> flatten(const Path& path, float tolerance) {
    std::vector<Contour> out;
    std::size_t pi = 0;
    for (const Path::Verb v : path.verbs()) {
        switch (v) {
            case Path::Verb::Move: out.emplace_back(); out.back().pts.push_back(path.points()[pi++]); break;
            case Path::Verb::Line: if (!out.empty()) out.back().pts.push_back(path.points()[pi]); ++pi; break;
            case Path::Verb::Quad:
                if (!out.empty() && !out.back().pts.empty()) addQuad(out.back().pts, out.back().pts.back(), path.points()[pi], path.points()[pi + 1], tolerance);
                pi += 2; break;
            case Path::Verb::Cubic:
                if (!out.empty() && !out.back().pts.empty()) addCubic(out.back().pts, out.back().pts.back(), path.points()[pi], path.points()[pi + 1], path.points()[pi + 2], tolerance);
                pi += 3; break;
            case Path::Verb::Close:
                if (!out.empty()) { out.back().closed = true; const Point start = out.back().pts.front(); out.emplace_back(); out.back().pts.push_back(start); }   // a following segment starts where this one did
                break;
        }
    }
    std::erase_if(out, [](const Contour& c) { return c.pts.size() < 2 && !c.closed; });
    return out;
}

Mask rasterizeFill(const Path& path, FillRule rule, float dx, float dy, int maxSide) {
    std::vector<std::vector<Point>> polys;
    for (Contour& c : flatten(path, 0.02f)) if (c.pts.size() >= 3) polys.push_back(std::move(c.pts));   // an open sub-path is filled as if closed
    return rasterize(polys, rule, dx, dy, maxSide);
}

Mask rasterizeStroke(const Path& path, const StrokeStyle& style, float dx, float dy, int maxSide) {
    return rasterize(strokePolygons(flatten(path, 0.02f), style, 0.02f), FillRule::NonZero, dx, dy, maxSide);
}

}  // namespace darksister
