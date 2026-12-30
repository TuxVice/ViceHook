#include "overlay/fonts.h"

#include <stb/stb_truetype.h>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstring>

namespace vh::overlay {

uint32_t nextCodePoint(std::string_view s, size_t& i) {
    const auto c = static_cast<unsigned char>(s[i]);
    const size_t len = c < 0x80 ? 1 : (c >> 5) == 6 ? 2 : (c >> 4) == 14 ? 3 : (c >> 3) == 30 ? 4 : 0;
    if (!len || i + len > s.size()) {
        i++;
        return 0xFFFD;
    }
    uint32_t cp = len == 1 ? c : len == 2 ? (c & 0x1F) : len == 3 ? (c & 0x0F) : (c & 0x07);
    for (size_t k = 1; k < len; k++) {
        const auto b = static_cast<unsigned char>(s[i + k]);
        if ((b >> 6) != 2) {
            i++;
            return 0xFFFD;
        }
        cp = (cp << 6) | (b & 0x3F);
    }
    i += len;
    return cp;
}

namespace {

/** a table of the font's by its tag, its offset in the file or 0 (stb_truetype keeps its own finder to itself) */
uint32_t findTable(const stbtt_fontinfo& info, const char* tag) {
    const uint8_t* d = info.data;
    const uint32_t at = static_cast<uint32_t>(info.fontstart);
    const int tables = (d[at + 4] << 8) | d[at + 5];
    for (int i = 0; i < tables; i++) {
        const uint8_t* rec = d + at + 12 + i * 16;
        if (std::memcmp(rec, tag, 4) == 0)
            return (static_cast<uint32_t>(rec[8]) << 24) | (rec[9] << 16) | (rec[10] << 8) | rec[11];
    }
    return 0;
}

}  // namespace

struct Font::Impl {
    std::vector<uint8_t> bytes;
    stbtt_fontinfo info{};
    int ascent = 0, descent = 0, gap = 0;
};

Font::Font() : impl_(std::make_unique<Impl>()) {}

Font::~Font() = default;

bool Font::load(std::vector<uint8_t> bytes, int index) {
    impl_->bytes = std::move(bytes);
    const int offset = stbtt_GetFontOffsetForIndex(impl_->bytes.data(), index);
    if (impl_->bytes.empty() || offset < 0 || !stbtt_InitFont(&impl_->info, impl_->bytes.data(), offset)) {
        impl_->bytes.clear();
        return false;
    }
    stbtt_GetFontVMetrics(&impl_->info, &impl_->ascent, &impl_->descent, &impl_->gap);
    return true;
}

int Font::glyph(uint32_t cp) const { return impl_->bytes.empty() ? 0 : stbtt_FindGlyphIndex(&impl_->info, static_cast<int>(cp)); }

float Font::scale(float px) const { return impl_->bytes.empty() ? 0 : stbtt_ScaleForMappingEmToPixels(&impl_->info, px); }

float Font::advance(int glyph, float px) const {
    int adv = 0, lsb = 0;
    stbtt_GetGlyphHMetrics(&impl_->info, glyph, &adv, &lsb);
    return adv * scale(px);
}

float Font::kern(int a, int b, float px) const { return stbtt_GetGlyphKernAdvance(&impl_->info, a, b) * scale(px); }

float Font::ascent(float px) const { return impl_->ascent * scale(px); }

float Font::lineHeight(float px) const { return (impl_->ascent - impl_->descent + impl_->gap) * scale(px); }

void Font::box(int glyph, float px, int out[4]) const {
    const float s = scale(px);
    stbtt_GetGlyphBitmapBox(&impl_->info, glyph, s, s, &out[0], &out[1], &out[2], &out[3]);
}

void Font::render(int glyph, float px, uint8_t* out, int w, int h, int stride) const {
    const float s = scale(px);
    stbtt_MakeGlyphBitmap(&impl_->info, out, w, h, stride, s, s, glyph);
}

std::string Font::family() const {
    // utf-16 big endian in the Microsoft platform's records, plain bytes in the Mac's
    for (int id : {16, 1})
        for (auto [platform, encoding, language] : {std::array{3, 1, 0x409}, std::array{1, 0, 0}}) {
            int len = 0;
            const char* s = stbtt_GetFontNameString(&impl_->info, &len, platform, encoding, language, id);
            if (!s || len <= 0) continue;
            std::string out;
            if (platform == 3) {
                for (int i = 0; i + 1 < len; i += 2)
                    if (!s[i] && static_cast<unsigned char>(s[i + 1]) < 0x80) out += s[i + 1];
            } else {
                out.assign(s, static_cast<size_t>(len));
            }
            if (!out.empty()) return out;
        }
    return "";
}

int Font::weight() const {
    if (impl_->bytes.empty()) return 400;
    const uint8_t* data = impl_->info.data;
    const uint32_t os2 = findTable(impl_->info, "OS/2");
    if (!os2) return 400;
    return (data[os2 + 4] << 8) | data[os2 + 5];
}

bool Font::italic() const {
    if (impl_->bytes.empty()) return false;
    const uint8_t* data = impl_->info.data;
    const uint32_t os2 = findTable(impl_->info, "OS/2");
    return os2 && (data[os2 + 63] & 1);
}

Layout layout(const Font& font, std::string_view text, const LayoutOptions& o) {
    Layout out;
    const float lineH = font.lineHeight(o.px) * (o.lineSpacing > 0 ? o.lineSpacing : 1);
    const float base = font.ascent(o.px);
    const float track = o.tracking * o.px;
    float x = 0;
    int prev = 0;
    size_t line = 0;   // the open line's first glyph
    size_t space = 0;  // after the open line's last space: where a wrap breaks, 0 for none
    float spaceX = 0;  // the pen after that space
    float spaceAt = 0; // and before it: the line's width when it breaks there
    out.lineStarts.push_back(0);
    auto endLine = [&](float width) {
        out.lineWidths.push_back(width);
        out.width = std::max(out.width, width);
    };
    for (size_t i = 0; i < text.size();) {
        const uint32_t cp = nextCodePoint(text, i);
        const float y = base + lineH * static_cast<float>(out.lineWidths.size());
        if (cp == '\n') {
            endLine(x);
            out.lineStarts.push_back(out.glyphs.size());
            x = 0, prev = 0, line = out.glyphs.size(), space = 0;
            continue;
        }
        if (cp == '\r') continue;
        const int g = font.glyph(cp == '\t' ? ' ' : cp);
        if (prev && o.kerning) x += font.kern(prev, g, o.px);
        const float adv = font.advance(g, o.px) + track;
        if (o.wrap > 0 && x + adv > o.wrap && out.glyphs.size() > line && cp != ' ') {
            // break after the last space, or before this glyph when the line has none
            const size_t at = space > line ? space : out.glyphs.size();
            const float moved = space > line ? spaceX : x;
            endLine(space > line ? spaceAt : x);
            out.lineStarts.push_back(at);
            const float lineY = base + lineH * static_cast<float>(out.lineWidths.size());
            for (size_t k = at; k < out.glyphs.size(); k++) out.glyphs[k].x -= moved, out.glyphs[k].y = lineY;
            x -= moved;
            line = at, space = 0;
            out.glyphs.push_back({g, x, lineY});
            x += adv;
            prev = g;
            continue;
        }
        if (cp == ' ') spaceAt = x;
        out.glyphs.push_back({g, x, y});
        x += adv;
        prev = g;
        if (cp == ' ') space = out.glyphs.size(), spaceX = x;
    }
    endLine(x);
    out.height = lineH * static_cast<float>(out.lineWidths.size());
    return out;
}

GlyphAtlas::GlyphAtlas(int size) : size_(size), pixels_(static_cast<size_t>(size) * size * 4, 0) {
    // white everywhere: the coverage is the alpha alone
    for (size_t i = 0; i < pixels_.size(); i += 4) pixels_[i] = pixels_[i + 1] = pixels_[i + 2] = 255;
    reset();
}

size_t GlyphAtlas::KeyHash::operator()(const Key& k) const {
    return std::hash<uint64_t>()((static_cast<uint64_t>(k.font) << 48) ^ (static_cast<uint64_t>(k.px) << 32) ^
                                 static_cast<uint32_t>(k.glyph));
}

float GlyphAtlas::bucket(float px) { return std::clamp(std::round(px), 6.0f, 160.0f); }

const AtlasGlyph* GlyphAtlas::get(const Font& font, int fontId, int glyph, float px) {
    const int b = static_cast<int>(bucket(px));
    const Key k{fontId, glyph, b};
    if (auto it = glyphs_.find(k); it != glyphs_.end()) return &it->second;
    int box[4];
    font.box(glyph, static_cast<float>(b), box);
    const int w = std::max(0, box[2] - box[0]), h = std::max(0, box[3] - box[1]);
    AtlasGlyph g{0, 0, 0, 0, static_cast<float>(box[0]), static_cast<float>(box[1]), w, h, static_cast<float>(b)};
    if (w && h) {
        // a pixel apart, so a scaled glyph doesn't sample its neighbour
        if (shelfX_ + w + 1 > size_) shelfX_ = 1, shelfY_ += shelfH_ + 1, shelfH_ = 0;
        if (w + 2 > size_ || shelfY_ + h + 1 > size_) return nullptr;
        std::vector<uint8_t> cover(static_cast<size_t>(w) * h);
        font.render(glyph, static_cast<float>(b), cover.data(), w, h, w);
        for (int y = 0; y < h; y++)
            for (int x = 0; x < w; x++)
                pixels_[(static_cast<size_t>(shelfY_ + y) * size_ + shelfX_ + x) * 4 + 3] = cover[static_cast<size_t>(y) * w + x];
        const float s = static_cast<float>(size_);
        g.u0 = shelfX_ / s, g.v0 = shelfY_ / s, g.u1 = (shelfX_ + w) / s, g.v1 = (shelfY_ + h) / s;
        if (dirtyHi_ <= dirtyLo_) dirtyLo_ = shelfY_, dirtyHi_ = shelfY_ + h;
        dirtyLo_ = std::min(dirtyLo_, shelfY_), dirtyHi_ = std::max(dirtyHi_, shelfY_ + h);
        shelfX_ += w + 1;
        shelfH_ = std::max(shelfH_, h);
    }
    return &glyphs_.emplace(k, g).first->second;
}

void GlyphAtlas::reset() {
    glyphs_.clear();
    for (size_t i = 3; i < pixels_.size(); i += 4) pixels_[i] = 0;
    shelfX_ = 1, shelfY_ = 1, shelfH_ = 0;
    dirtyLo_ = 0, dirtyHi_ = size_;
}

float GlyphAtlas::used() const { return static_cast<float>(shelfY_ + shelfH_) / static_cast<float>(size_); }

void GlyphAtlas::takeDirty(int* first, int* count) {
    *first = dirtyLo_;
    *count = std::max(0, dirtyHi_ - dirtyLo_);
    dirtyLo_ = dirtyHi_ = 0;
}

}  // namespace vh::overlay
