// Fonts for the overlay's text: TrueType and OpenType files read with stb_truetype, measured on any thread, and their
// glyphs rasterised into one atlas the HUD thread uploads into a canvas. No host here: the tests use it as it is.
#pragma once
#include <cstdint>
#include <memory>
#include <string>
#include <string_view>
#include <unordered_map>
#include <vector>

namespace vh::overlay {

/**
 * the next code point of a UTF-8 text
 *
 * @param s the text
 * @param i where to read, moved past the code point
 *
 * @returns {uint32_t} the code point, U+FFFD for a bad sequence
 */
uint32_t nextCodePoint(std::string_view s, size_t& i);

/** one face of a font file, read-only once loaded, so any thread may measure with it */
class Font {
public:
    Font();
    ~Font();
    Font(const Font&) = delete;
    Font& operator=(const Font&) = delete;

    /**
     * load a face from a font file's bytes
     *
     * @param bytes the file, kept by the font
     * @param index the face in a collection (.ttc)
     *
     * @returns {bool} it is a font stb_truetype reads
     */
    bool load(std::vector<uint8_t> bytes, int index = 0);

    /** the glyph of a code point, 0 when the font lacks it */
    int glyph(uint32_t cp) const;

    /** pixels per font unit for an em of PX pixels */
    float scale(float px) const;

    /** the glyph's advance in pixels at an em of PX */
    float advance(int glyph, float px) const;

    /** kerning between two glyphs in pixels at an em of PX */
    float kern(int a, int b, float px) const;

    /** above the baseline, in pixels at an em of PX */
    float ascent(float px) const;

    /** a line's height (ascent, descent and gap), in pixels at an em of PX */
    float lineHeight(float px) const;

    /** the glyph's box around its pen point, in pixels at an em of PX: x0, y0 (up is negative), x1, y1 */
    void box(int glyph, float px, int out[4]) const;

    /**
     * the glyph's coverage
     *
     * @param glyph the glyph
     * @param px the em in pixels
     * @param out where the w x h bytes go, w and h from box
     * @param w its width
     * @param h its height
     * @param stride bytes from row to row
     */
    void render(int glyph, float px, uint8_t* out, int w, int h, int stride) const;

    /** the family name (name id 16, else 1) */
    std::string family() const;

    /** OS/2 usWeightClass, 400 when it has none */
    int weight() const;

    /** fsSelection says italic */
    bool italic() const;

private:
    struct Impl;
    std::unique_ptr<Impl> impl_;
};

/** how text is laid out */
struct LayoutOptions {
    float px = 16;            // the em in pixels
    float tracking = 0;       // extra space after each letter, a fraction of the em
    bool kerning = true;      // the font's kerning
    float wrap = 0;           // break lines at this width in pixels, 0 for no breaks but the text's own
    float lineSpacing = 1;    // the line height as a multiple of the font's
};

/** one glyph placed: its pen point on the baseline, in pixels from the text's top left */
struct Placed {
    int glyph;
    float x, y;
};

/** a text laid out */
struct Layout {
    std::vector<Placed> glyphs;
    std::vector<float> lineWidths;  // each line's width
    std::vector<size_t> lineStarts; // each line's first glyph in glyphs
    float width = 0;                // the widest line
    float height = 0;               // every line's height
};

/**
 * lay a text out, left aligned from 0, 0: the caller moves each line for its alignment
 *
 * @param font the font
 * @param text UTF-8, "\n" starts a line
 * @param o how
 *
 * @returns {Layout} the glyphs and lines
 */
Layout layout(const Font& font, std::string_view text, const LayoutOptions& o);

/** a glyph's place in the atlas */
struct AtlasGlyph {
    float u0, v0, u1, v1;  // in 0..1 of the atlas
    float x0, y0;          // its box from the pen point, in pixels at the size it was made at
    int w, h;              // its size in pixels at that size
    float px;              // the size it was made at
};

/**
 * the glyphs of every font in one RGBA picture (white, the coverage in alpha), packed in shelves; one thread's alone
 */
class GlyphAtlas {
public:
    explicit GlyphAtlas(int size = 2048);

    /**
     * a glyph, made the first time it is asked for
     *
     * @param font the font
     * @param fontId a number for the font, unique while the atlas lives
     * @param glyph the glyph
     * @param px the em in pixels, rounded and kept between 6 and 160: bigger text scales a glyph up
     *
     * @returns {const AtlasGlyph*} its place, null when it doesn't fit: reset() and lay the frame again
     */
    const AtlasGlyph* get(const Font& font, int fontId, int glyph, float px);

    /** empty it, when it is full */
    void reset();

    /** how much of it is in use, 0..1 */
    float used() const;

    int size() const { return size_; }
    const std::vector<uint8_t>& pixels() const { return pixels_; }

    /** the rows changed since the last take: first and count, count 0 for none */
    void takeDirty(int* first, int* count);

    /** the size a glyph is made at for text at PX */
    static float bucket(float px);

private:
    int size_;
    std::vector<uint8_t> pixels_;
    struct Key {
        int font, glyph, px;
        bool operator==(const Key&) const = default;
    };
    struct KeyHash {
        size_t operator()(const Key& k) const;
    };
    std::unordered_map<Key, AtlasGlyph, KeyHash> glyphs_;
    int shelfX_ = 1, shelfY_ = 1, shelfH_ = 0;
    int dirtyLo_ = 0, dirtyHi_ = 0;
};

}  // namespace vh::overlay
