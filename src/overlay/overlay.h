// What the overlay's exports (overlay/api.cpp) and its painter (overlay/render.cpp) share: the published frame, the
// fonts and the textures.
#pragma once
#include "overlay/drawlist.h"
#include "overlay/fonts.h"
#include "overlay/images.h"

#include <cstdint>
#include <memory>

namespace vh::overlay {

/** the frame the tick published last, for the painter */
std::shared_ptr<const DrawList> published();

/**
 * a font by drawTextFont's number: 0 to 5 the bundled ones, 64 and up createFont's, any other 0
 *
 * @param id the number
 * @param key a number for the glyph atlas, the same for the same font
 *
 * @returns {const Font*} the font, null when not even font 0 loads
 */
const Font* fontFor(int id, int* key = nullptr);

/** the em in pixels for drawText's SIZE in a window HEIGHT pixels high: never under 6 */
float textPx(float size, float height);

/** a texture as the painter sees it */
struct TextureView {
    std::shared_ptr<const Image> image;  // null while it decodes, or when it can't be
    uint64_t version = 0;                // changes when its pixels do
};

/**
 * a texture for this frame: one not decoded yet is queued for the worker
 *
 * @param id createTexture's number
 *
 * @returns {TextureView} its picture now
 */
TextureView textureFor(int id);

/** the painter's surface size, for measuring on other threads */
void setSize(float w, float h);

}  // namespace vh::overlay
