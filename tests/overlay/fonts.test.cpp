#include "overlay/fonts.h"
#include "overlay/images.h"

#include "support/check.h"

#include <string>

int main() {
    using namespace vh::overlay;

    // utf-8, with a bad byte read as U+FFFD
    std::string s = "a\xC3\xA9\xFF";
    size_t i = 0;
    CHECK(nextCodePoint(s, i) == 'a');
    CHECK(nextCodePoint(s, i) == 0xE9);
    CHECK(nextCodePoint(s, i) == 0xFFFD);
    CHECK(i == s.size());

    // the bundled fonts load, and know their names and weights
    auto bytes = readFile("assets/fonts/NotoSans-SemiBold.ttf");
    CHECK(bytes.has_value());
    Font f;
    CHECK(bytes && f.load(std::move(*bytes)));
    CHECK(f.family().find("Noto Sans") == 0);
    CHECK(f.weight() == 600);
    CHECK(!f.italic());
    CHECK(f.glyph('A') != 0);
    CHECK(f.lineHeight(20) > 20);

    Font bad;
    CHECK(!bad.load({1, 2, 3, 4}));

    // a layout: twice the text is twice as wide, a line break makes two lines
    LayoutOptions o;
    o.px = 32;
    const Layout one = layout(f, "Vice", o);
    const Layout two = layout(f, "ViceVice", o);
    CHECK(one.width > 0);
    CHECK_NEAR(two.width, one.width * 2, 2.0);
    const Layout lines = layout(f, "Vice\nCity", o);
    CHECK(lines.lineWidths.size() == 2);
    CHECK_NEAR(lines.height, f.lineHeight(32) * 2, 1e-3);
    CHECK(lines.glyphs[4].y > lines.glyphs[0].y);

    // wrapping breaks at the last space that fits
    o.wrap = layout(f, "Vice City", o).width + 1;
    const Layout wrapped = layout(f, "Vice City Vice", o);
    CHECK(wrapped.lineWidths.size() == 2);
    CHECK(wrapped.width <= o.wrap);
    CHECK_NEAR(wrapped.glyphs[wrapped.lineStarts[1]].x, 0, 1e-3);

    // tracking widens each letter
    o.wrap = 0;
    o.tracking = 0.1f;
    CHECK(layout(f, "Vice", o).width > one.width + 4 * 3);

    // the atlas: a glyph once, the same place the second time, rows to upload
    GlyphAtlas atlas(256);
    int first = 0, count = 0;
    atlas.takeDirty(&first, &count);
    const AtlasGlyph* g = atlas.get(f, 0, f.glyph('A'), 24);
    CHECK(g != nullptr);
    if (g) {
        CHECK(g->w > 0 && g->h > 0 && g->u1 > g->u0 && g->v1 > g->v0);
        CHECK(atlas.get(f, 0, f.glyph('A'), 24.2f) == g);
        atlas.takeDirty(&first, &count);
        CHECK(count >= g->h);
        // some coverage landed in the atlas' alpha
        bool ink = false;
        for (size_t k = 3; k < atlas.pixels().size(); k += 4) ink |= atlas.pixels()[k] != 0;
        CHECK(ink);
    }
    CHECK(GlyphAtlas::bucket(2) == 6 && GlyphAtlas::bucket(500) == 160);
    // it fills up and says so, and is empty again after a reset
    GlyphAtlas tiny(32);
    bool full = false;
    for (uint32_t cp = 'A'; cp <= 'Z' && !full; cp++) full = !tiny.get(f, 0, f.glyph(cp), 40);
    CHECK(full);
    tiny.reset();
    CHECK(tiny.used() < 0.1f);
    RESULT();
}
