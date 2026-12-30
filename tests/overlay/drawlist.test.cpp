#include "overlay/drawlist.h"

#include "support/check.h"

#include <cmath>
#include <limits>
#include <vector>

int main() {
    using namespace vh::overlay;

    // 0xRRGGBBAA in straight 0..1
    const Color c = rgba(0xFF800040);
    CHECK_NEAR(c.r, 1.0, 1e-6);
    CHECK_NEAR(c.g, 128 / 255.0, 1e-6);
    CHECK_NEAR(c.b, 0.0, 1e-6);
    CHECK_NEAR(c.a, 64 / 255.0, 1e-6);

    // numbers a drawing call takes
    CHECK(usable({0, 0.5f, -3, 1e6f}));
    CHECK(!usable({std::numeric_limits<float>::quiet_NaN()}));
    CHECK(!usable({std::numeric_limits<float>::infinity()}));
    CHECK(!usable({2e6f}));

    // a mask's box: the cells it lets through, stretched over the window
    std::vector<uint8_t> grid(4 * 2, 0);
    float box[4];
    CHECK(!maskBounds(grid.data(), 4, 2, box));
    grid[1] = 255;          // row 0, column 1
    grid[4 + 2] = 10;       // row 1, column 2
    CHECK(maskBounds(grid.data(), 4, 2, box));
    CHECK_NEAR(box[0], 0.25, 1e-6);
    CHECK_NEAR(box[1], 0.0, 1e-6);
    CHECK_NEAR(box[2], 0.5, 1e-6);
    CHECK_NEAR(box[3], 1.0, 1e-6);
    CHECK(!maskBounds(nullptr, 4, 2, box));

    // a layer recorded with the same calls is the same
    DrawList a, b;
    Cmd r{Op::Rect};
    r.x = 0.1f, r.c0 = rgba(0xFFFFFFFF);
    a.cmds.push_back(r);
    b.cmds.push_back(r);
    CHECK(sameCalls(a, b));
    b.cmds[0].x = 0.2f;
    CHECK(!sameCalls(a, b));
    b.cmds[0].x = 0.1f;
    b.cmds[0].text = "x";
    CHECK(!sameCalls(a, b));
    RESULT();
}
