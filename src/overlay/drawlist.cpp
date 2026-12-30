#include "overlay/drawlist.h"

#include <algorithm>
#include <cmath>
#include <cstring>

namespace vh::overlay {

bool usable(std::initializer_list<float> v) {
    for (float f : v)
        if (!std::isfinite(f) || std::fabs(f) > 1e6f) return false;
    return true;
}

bool maskBounds(const uint8_t* alpha, int w, int h, float out[4]) {
    if (!alpha || w < 1 || h < 1) return false;
    int x0 = w, y0 = h, x1 = -1, y1 = -1;
    for (int y = 0; y < h; y++)
        for (int x = 0; x < w; x++)
            if (alpha[static_cast<size_t>(y) * w + x]) x0 = std::min(x0, x), y0 = std::min(y0, y), x1 = std::max(x1, x), y1 = std::max(y1, y);
    if (x1 < 0) return false;
    // the grid is stretched over the window: a cell is 1/w wide
    out[0] = static_cast<float>(x0) / w, out[1] = static_cast<float>(y0) / h;
    out[2] = static_cast<float>(x1 + 1 - x0) / w, out[3] = static_cast<float>(y1 + 1 - y0) / h;
    return true;
}

namespace {

bool same(const Color& a, const Color& b) { return a.r == b.r && a.g == b.g && a.b == b.b && a.a == b.a; }

bool sameCmd(const Cmd& a, const Cmd& b) {
    return a.op == b.op && a.x == b.x && a.y == b.y && a.w == b.w && a.h == b.h && same(a.c0, b.c0) && same(a.c1, b.c1) &&
           a.f0 == b.f0 && a.f1 == b.f1 && a.i0 == b.i0 && a.i1 == b.i1 && a.sx == b.sx && a.sy == b.sy && a.sw == b.sw &&
           a.sh == b.sh && a.text == b.text && a.pts == b.pts && std::memcmp(&a.style, &b.style, sizeof(VhTextStyle)) == 0 &&
           a.layer == b.layer;
}

}  // namespace

bool sameCalls(const DrawList& a, const DrawList& b) {
    if (a.cmds.size() != b.cmds.size()) return false;
    for (size_t i = 0; i < a.cmds.size(); i++)
        if (!sameCmd(a.cmds[i], b.cmds[i])) return false;
    return true;
}

}  // namespace vh::overlay
