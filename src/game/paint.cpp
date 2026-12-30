#include "game/paint.h"

#include <cmath>
#include <iterator>
#include <mutex>
#include <vector>

namespace vh::paint {

namespace {

struct PaintColour {
    uint32_t part, rgb;
};
#include "game/data/paintcolours.inc"

struct Lab {
    float L, a, b;
};

/** an sRGB colour in CIELAB, D65 */
Lab toLab(uint32_t rgb) {
    const auto lin = [](float c) { return c <= 0.04045f ? c / 12.92f : powf((c + 0.055f) / 1.055f, 2.4f); };
    const float r = lin(((rgb >> 16) & 255) / 255.f), g = lin(((rgb >> 8) & 255) / 255.f), b = lin((rgb & 255) / 255.f);
    const float x = (0.4124564f * r + 0.3575761f * g + 0.1804375f * b) / 0.95047f, y = 0.2126729f * r + 0.7151522f * g + 0.0721750f * b,
                z = (0.0193339f * r + 0.1191920f * g + 0.9503041f * b) / 1.08883f;
    const auto f = [](float t) { return t > 0.008856f ? cbrtf(t) : 7.787f * t + 16.f / 116.f; };
    return {116.f * f(y) - 16.f, 500.f * (f(x) - f(y)), 200.f * (f(y) - f(z))};
}

struct PaintSlot {
    const PaintColour* parts;
    size_t n;
    std::vector<Lab> lab;
};
PaintSlot g_paint[5] = {{kPaint1, std::size(kPaint1), {}}, {kPaint2, std::size(kPaint2), {}}, {kPaint3, std::size(kPaint3), {}},
                        {kPaint4, std::size(kPaint4), {}}, {kPaint5, std::size(kPaint5), {}}};
std::once_flag g_paintLab;

}  // namespace

bool nearest(int slot, uint32_t rgb, uint32_t* part, uint32_t* colour, float* distance) {
    if (slot < 1 || slot > 5) return false;
    std::call_once(g_paintLab, [] {
        for (PaintSlot& s : g_paint)
            for (size_t i = 0; i < s.n; i++) s.lab.push_back(toLab(s.parts[i].rgb));
    });
    const PaintSlot& s = g_paint[slot - 1];
    const Lab want = toLab(rgb & 0xFFFFFF);
    size_t best = 0;
    float bestD = 1e30f;
    for (size_t i = 0; i < s.n; i++) {
        const float dl = s.lab[i].L - want.L, da = s.lab[i].a - want.a, db = s.lab[i].b - want.b, d = dl * dl + da * da + db * db;
        if (d < bestD) bestD = d, best = i;
    }
    if (part) *part = s.parts[best].part;
    if (colour) *colour = s.parts[best].rgb;
    if (distance) *distance = sqrtf(bestD);
    return true;
}

}  // namespace vh::paint
