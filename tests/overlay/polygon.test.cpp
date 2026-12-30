#include "overlay/polygon.h"

#include "support/check.h"

#include <cmath>

namespace {

/** the area the triangles cover */
float area(const std::vector<vh::overlay::Point>& p, const std::vector<uint32_t>& t) {
    float sum = 0;
    for (size_t i = 0; i + 2 < t.size(); i += 3) {
        const auto& a = p[t[i]];
        const auto& b = p[t[i + 1]];
        const auto& c = p[t[i + 2]];
        sum += std::fabs((b.x - a.x) * (c.y - a.y) - (b.y - a.y) * (c.x - a.x)) / 2;
    }
    return sum;
}

}  // namespace

int main() {
    using namespace vh::overlay;

    // a square, either winding
    std::vector<Point> sq = {{0, 0}, {10, 0}, {10, 10}, {0, 10}};
    auto t = triangulate(sq);
    CHECK(t.size() == 6);
    CHECK_NEAR(area(sq, t), 100, 1e-3);
    std::vector<Point> back(sq.rbegin(), sq.rend());
    CHECK_NEAR(area(back, triangulate(back)), 100, 1e-3);

    // a concave L: the ears cover it exactly, no more
    std::vector<Point> l = {{0, 0}, {10, 0}, {10, 4}, {4, 4}, {4, 10}, {0, 10}};
    bool crossed = true;
    t = triangulate(l, &crossed);
    CHECK(!crossed);
    CHECK(t.size() == 12);
    CHECK_NEAR(area(l, t), 64, 1e-3);

    // a bow tie crosses itself: a fan
    std::vector<Point> bow = {{0, 0}, {10, 10}, {10, 0}, {0, 10}};
    t = triangulate(bow, &crossed);
    CHECK(crossed);
    CHECK(t.size() == 6);
    CHECK(triangulate({{0, 0}, {1, 1}}).empty());

    // rounded rectangles: four corners alone without a radius, round ones inside the box with one
    CHECK(roundedRect(0, 0, 10, 20, 0).size() == 4);
    const auto rr = roundedRect(0, 0, 100, 50, 10);
    CHECK(rr.size() == static_cast<size_t>(4 * (cornerSteps(10) + 1)));
    for (const Point& p : rr) CHECK(p.x >= -1e-3f && p.x <= 100.001f && p.y >= -1e-3f && p.y <= 50.001f);
    CHECK(roundedRect(0, 0, 10, 10, 0, 3).size() == 16);
    // a radius past half the shorter side is cut to it
    for (const Point& p : roundedRect(0, 0, 10, 4, 50)) CHECK(p.y >= -1e-3f && p.y <= 4.001f);

    // a band joins two outlines of as many points
    const auto ring = band(4);
    CHECK(ring.size() == 24);
    for (uint32_t i : ring) CHECK(i < 8);

    // a line's quad is as wide as asked
    const auto q = lineQuad({0, 0}, {10, 0}, 4);
    CHECK(q.size() == 4);
    CHECK_NEAR(std::fabs(q[0].y - q[3].y), 4, 1e-4);
    CHECK(lineQuad({1, 1}, {1, 1}, 4).empty());
    RESULT();
}
