// Shapes as triangles for PengVIn's draw_mesh: polygons, rounded rectangles and their outlines, and thick lines. No
// host here: the tests use it as it is.
#pragma once
#include <cstdint>
#include <vector>

namespace vh::overlay {

struct Point {
    float x, y;
};

/**
 * triangles that fill a polygon, by ear clipping
 *
 * a polygon whose edges cross falls back to a fan, which fills a star but not every
 * shape the way even-odd does
 *
 * @param pts its points, either winding
 * @param crossed set when it fell back, may be null
 *
 * @returns {std::vector<uint32_t>} three indices into pts for each triangle
 */
std::vector<uint32_t> triangulate(const std::vector<Point>& pts, bool* crossed = nullptr);

/**
 * a rounded rectangle's outline, clockwise from its top left corner
 *
 * @param x its left
 * @param y its top
 * @param w its width
 * @param h its height
 * @param r the corners' radius, cut to half the shorter side
 * @param steps segments a corner has, -1 for as many as its radius needs: a shape and its inner line take the same
 *
 * @returns {std::vector<Point>} the outline, the four corners alone when r is under half a pixel and steps is -1
 */
std::vector<Point> roundedRect(float x, float y, float w, float h, float r, int steps = -1);

/** the segments a corner of radius R needs to look round: about one every 3 pixels of arc, 2 to 16 */
int cornerSteps(float r);

/**
 * the band between an outline and the same outline moved in, for a convex shape's line
 *
 * @param count how many points each outline has: the outer's come first, then the inner's
 *
 * @returns {std::vector<uint32_t>} the band's triangles
 */
std::vector<uint32_t> band(size_t count);

/**
 * a line's four corners, with flat ends
 *
 * @param a one end
 * @param b the other
 * @param width its width
 *
 * @returns {std::vector<Point>} the corners, empty for a line of no length
 */
std::vector<Point> lineQuad(Point a, Point b, float width);

}  // namespace vh::overlay
