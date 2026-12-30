// game/paint.h: the nearest paint part to an RGB
#include "game/paint.h"

#include "support/check.h"

int main() {
    using vh::paint::nearest;

    // a colour the palette has is its own nearest, at no distance: Paint 1's first part stands for 0x404243
    uint32_t part = 0, colour = 0;
    float distance = -1;
    CHECK(nearest(1, 0x404243, &part, &colour, &distance));
    CHECK(colour == 0x404243 && distance < 0.01f && part != 0);

    // another colour lands on one of the slot's parts, some way off
    CHECK(nearest(5, 0xFF00FF, &part, &colour, &distance) && part != 0 && distance >= 0);
    // the alpha byte doesn't count
    uint32_t again = 0;
    CHECK(nearest(5, 0x7FFF00FF, &again, nullptr, nullptr) && again == part);
    // null outputs are fine
    CHECK(nearest(3, 0x000000, nullptr, nullptr, nullptr));

    // a slot outside 1 to 5 leaves the outputs alone
    part = 7, colour = 7, distance = 7;
    CHECK(!nearest(0, 0xFFFFFF, &part, &colour, &distance) && !nearest(6, 0, &part, &colour, &distance));
    CHECK(part == 7 && colour == 7 && distance == 7);
    RESULT();
}
