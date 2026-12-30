#include "overlay/images.h"

#include "support/check.h"

#include <vector>

namespace {

// a 2 x 1 picture as a 24-bit BMP: a red pixel, then a green one
std::vector<uint8_t> bmp() {
    std::vector<uint8_t> b = {'B', 'M', 62, 0, 0, 0, 0, 0, 0, 0, 54, 0, 0, 0,  // file header
                              40, 0, 0, 0, 2, 0, 0, 0, 1, 0, 0, 0, 1, 0, 24, 0, 0, 0, 0, 0, 8, 0, 0, 0,
                              0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0,
                              0, 0, 255, 0, 255, 0, 0, 0};  // BGR, BGR, two bytes to pad the row to 4
    return b;
}

}  // namespace

int main() {
    using namespace vh::overlay;

    int w = 0, h = 0;
    CHECK(probe(bmp(), &w, &h) && w == 2 && h == 1);
    const auto img = decode(bmp());
    CHECK(img.has_value());
    if (img) {
        CHECK(img->width == 2 && img->height == 1 && img->frames.size() == 1);
        const auto& p = img->frames[0];
        CHECK(p[0] == 255 && p[1] == 0 && p[2] == 0 && p[3] == 255);
        CHECK(p[4] == 0 && p[5] == 255 && p[6] == 0 && p[7] == 255);
        CHECK(img->frameAt(12345) == 0);
    }
    CHECK(!decode({1, 2, 3}).has_value());
    CHECK(!probe({}, &w, &h));

    // premultiplied BGRA back to straight RGBA
    const uint32_t px[3] = {0x80400000u, 0xFF00FF00u, 0x00FFFFFFu};
    const auto rgba = fromPremultipliedBgra(px, 3);
    CHECK(rgba[0] == 128 && rgba[1] == 0 && rgba[2] == 0 && rgba[3] == 128);
    CHECK(rgba[4] == 0 && rgba[5] == 255 && rgba[6] == 0 && rgba[7] == 255);
    CHECK(rgba[8] == 0 && rgba[11] == 0);

    // a GIF's frames play by their delays, round and round
    Image gif;
    gif.frames.resize(3);
    gif.delays = {100, 50, 100};
    gif.duration = 250;
    CHECK(gif.frameAt(0) == 0);
    CHECK(gif.frameAt(120) == 1);
    CHECK(gif.frameAt(200) == 2);
    CHECK(gif.frameAt(260) == 0);
    RESULT();
}
