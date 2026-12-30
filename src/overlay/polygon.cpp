#include "overlay/polygon.h"

#include <algorithm>
#include <cmath>

namespace vh::overlay {

namespace {

float cross(Point o, Point a, Point b) { return (a.x - o.x) * (b.y - o.y) - (a.y - o.y) * (b.x - o.x); }

bool inside(Point p, Point a, Point b, Point c) {
    const float d1 = cross(a, b, p), d2 = cross(b, c, p), d3 = cross(c, a, p);
    const bool neg = d1 < 0 || d2 < 0 || d3 < 0, pos = d1 > 0 || d2 > 0 || d3 > 0;
    return !(neg && pos);
}

/** segments ab and cd cross, touching ends aside */
bool crosses(Point a, Point b, Point c, Point d) {
    const float d1 = cross(c, d, a), d2 = cross(c, d, b), d3 = cross(a, b, c), d4 = cross(a, b, d);
    return ((d1 > 0 && d2 < 0) || (d1 < 0 && d2 > 0)) && ((d3 > 0 && d4 < 0) || (d3 < 0 && d4 > 0));
}

/** two edges that aren't neighbours cross */
bool selfCrossing(const std::vector<Point>& pts) {
    const size_t n = pts.size();
    for (size_t i = 0; i < n; i++)
        for (size_t j = i + 2; j < n; j++) {
            if (i == 0 && j == n - 1) continue;  // the closing edge meets the first
            if (crosses(pts[i], pts[(i + 1) % n], pts[j], pts[(j + 1) % n])) return true;
        }
    return false;
}

std::vector<uint32_t> fan(size_t n) {
    std::vector<uint32_t> out;
    for (uint32_t i = 1; i + 1 < n; i++) out.insert(out.end(), {0, i, i + 1});
    return out;
}

}  // namespace

std::vector<uint32_t> triangulate(const std::vector<Point>& pts, bool* crossed) {
    if (crossed) *crossed = false;
    const size_t n = pts.size();
    if (n < 3) return {};
    if (selfCrossing(pts)) {
        if (crossed) *crossed = true;
        return fan(n);
    }
    float area = 0;
    for (size_t i = 0; i < n; i++) area += cross({0, 0}, pts[i], pts[(i + 1) % n]);
    const float sign = area < 0 ? -1.0f : 1.0f;
    std::vector<uint32_t> idx(n), out;
    for (size_t i = 0; i < n; i++) idx[i] = static_cast<uint32_t>(i);
    size_t guard = n * n;
    while (idx.size() > 3 && guard--) {
        bool clipped = false;
        for (size_t i = 0; i < idx.size(); i++) {
            const uint32_t a = idx[(i + idx.size() - 1) % idx.size()], b = idx[i], c = idx[(i + 1) % idx.size()];
            if (cross(pts[a], pts[b], pts[c]) * sign <= 0) continue;  // a reflex corner, or none at all
            bool ear = true;
            for (uint32_t k : idx)
                if (k != a && k != b && k != c && inside(pts[k], pts[a], pts[b], pts[c])) {
                    ear = false;
                    break;
                }
            if (!ear) continue;
            out.insert(out.end(), {a, b, c});
            idx.erase(idx.begin() + static_cast<long>(i));
            clipped = true;
            break;
        }
        // only points in a line are left: nothing more to fill
        if (!clipped) break;
    }
    if (idx.size() == 3) out.insert(out.end(), {idx[0], idx[1], idx[2]});
    return out;
}

int cornerSteps(float r) { return std::clamp(static_cast<int>(r * 1.5708f / 3), 2, 16); }

std::vector<Point> roundedRect(float x, float y, float w, float h, float r, int steps) {
    r = std::clamp(r, 0.0f, std::max(0.0f, std::min(w, h) / 2));
    if (steps < 0 && r < 0.5f) return {{x, y}, {x + w, y}, {x + w, y + h}, {x, y + h}};
    if (steps < 0) steps = cornerSteps(r);
    steps = std::max(steps, 1);
    const Point centres[4] = {{x + w - r, y + r}, {x + w - r, y + h - r}, {x + r, y + h - r}, {x + r, y + r}};
    std::vector<Point> out;
    for (int c = 0; c < 4; c++) {
        // top right from straight up, then bottom right, bottom left, top left
        const float start = -1.5708f + c * 1.5708f;
        for (int s = 0; s <= steps; s++) {
            const float t = start + 1.5708f * static_cast<float>(s) / static_cast<float>(steps);
            out.push_back({centres[c].x + r * std::cos(t), centres[c].y + r * std::sin(t)});
        }
    }
    return out;
}

std::vector<uint32_t> band(size_t count) {
    std::vector<uint32_t> out;
    const auto n = static_cast<uint32_t>(count);
    for (uint32_t i = 0; i < n; i++) {
        const uint32_t j = (i + 1) % n;
        out.insert(out.end(), {i, j, n + j, i, n + j, n + i});
    }
    return out;
}

std::vector<Point> lineQuad(Point a, Point b, float width) {
    const float dx = b.x - a.x, dy = b.y - a.y, len = std::sqrt(dx * dx + dy * dy);
    if (len <= 0) return {};
    const float nx = -dy / len * width / 2, ny = dx / len * width / 2;
    return {{a.x + nx, a.y + ny}, {b.x + nx, b.y + ny}, {b.x - nx, b.y - ny}, {a.x - nx, a.y - ny}};
}

}  // namespace vh::overlay
