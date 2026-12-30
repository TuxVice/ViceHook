// The overlay's draw calls as a list: built by the drawing exports on any thread, kept in layers, and painted by the
// HUD thread. Places are fractions of the window, as the exports take them; the painter turns them into pixels. No
// host here: the tests use it as it is.
#pragma once
#include <vicehook/main.h>

#include <cstdint>
#include <initializer_list>
#include <memory>
#include <string>
#include <vector>

namespace vh::overlay {

/** straight RGBA in 0..1 */
struct Color {
    float r = 0, g = 0, b = 0, a = 0;
};

/** 0xRRGGBBAA as a colour */
inline Color rgba(uint32_t v) {
    return {((v >> 24) & 0xFF) / 255.0f, ((v >> 16) & 0xFF) / 255.0f, ((v >> 8) & 0xFF) / 255.0f, (v & 0xFF) / 255.0f};
}

enum class Op : uint8_t {
    Rect,        // x y w h, c0
    Gradient,    // x y w h, c0 to c1, i0 across, f0 radius, f1 line
    Line,        // x y to w h, f0 width, c0
    Poly,        // pts, c0
    Text,        // text at x y, f0 size, c0, i0 align, i1 font
    Styled,      // text in the box x y w h, style
    Image,       // texture i0, frame i1 (-1: as it plays), x y w h, src part (sw 0: whole), c0 tint
    ImageAdd,    // texture i0 added, x y w h, c0 tint (SS/128 overdrive in rgb)
    ClipBegin,   // x y w h
    ClipEnd,
    Layer,       // layer, moved x y
};

struct DrawList;

struct Cmd {
    Op op;
    float x = 0, y = 0, w = 0, h = 0;
    Color c0, c1;
    float f0 = 0, f1 = 0;
    int i0 = 0, i1 = 0;
    float sx = 0, sy = 0, sw = 0, sh = 0;
    std::string text;
    std::vector<float> pts;
    VhTextStyle style{};
    std::shared_ptr<const DrawList> layer;
};

/** a frame's or a layer's calls */
struct DrawList {
    std::vector<Cmd> cmds;
    std::vector<char> open;  // what is open: c a clip, m a mask that clips, n a mask refused (nothing to end)
};

/**
 * a number every drawing call takes: finite and within 1e6 either way
 *
 * @param v the numbers
 *
 * @returns {bool} all of them are
 */
bool usable(std::initializer_list<float> v);

/**
 * where a mask's grid lets anything through, as a rectangle of the window
 *
 * @param alpha w x h bytes, rows from the top
 * @param w its width
 * @param h its height
 * @param out x, y, w and h in fractions of the window
 *
 * @returns {bool} some of it does
 */
bool maskBounds(const uint8_t* alpha, int w, int h, float out[4]);

/**
 * two lists hold the same calls, so a layer recorded again is not painted again
 *
 * @param a one
 * @param b the other
 *
 * @returns {bool} the same
 */
bool sameCalls(const DrawList& a, const DrawList& b);

}  // namespace vh::overlay
