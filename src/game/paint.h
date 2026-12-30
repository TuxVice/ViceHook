// Paint by RGB to the nearest colour the game has (upstream's W28). There is no custom RGB in this game: a car's colour
// is a paint part that stands for one palette colour (data/paintcolours.inc has all 830 of build 1.0.2.1, five slots),
// so a wanted RGB goes to the part whose colour is nearest, by CIE76 delta E. No game and no host.
#pragma once
#include <cstdint>

namespace vh::paint {

/**
 *
 * the paint part of a slot whose colour is nearest to an RGB
 *
 * @param slot 1 to 5: Paint 1 to Paint 5
 * @param rgb the colour wanted, 0xRRGGBB
 * @param part the part's id, may be null
 * @param colour the colour it stands for, 0xRRGGBB, may be null
 * @param distance how far that is from RGB (delta E), may be null
 *
 * @returns {bool} false for a slot outside 1 to 5, with the outputs left alone
 */
bool nearest(int slot, uint32_t rgb, uint32_t* part, uint32_t* colour, float* distance);

}  // namespace vh::paint
