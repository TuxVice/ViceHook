// The overlay's painter, in PengVIn's overlay callback on its HUD thread: the frame the tick published last, turned
// into the host's drawing calls in pixels. Text is drawn from one glyph atlas (overlay/fonts.cpp) in a canvas, and each
// texture has a canvas while it is drawn. A frame is walked twice: first to make the glyphs and pictures it needs and
// upload them, then to draw, so the atlas is never emptied halfway through a frame.
#include "core/vicehook.h"
#include "host/host.h"
#include "overlay/overlay.h"
#include "overlay/polygon.h"

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <memory>
#include <unordered_map>
#include <vector>

using namespace vh::overlay;

namespace {

constexpr size_t kMaxCanvases = 60;  // PengVIn gives a mod 64: the atlas has one, the rest are kept spare
constexpr int kMaxClips = 60;        // and 64 clips
constexpr int kMaxDepth = 8;         // layers in layers

const pengvin_overlay_t* S;
float W, H;
bool g_emit;      // the second walk: draw; the first only prepares
bool g_full;      // the atlas filled up during the first walk
int g_clips;      // clips open now
uint64_t g_frame;

std::unique_ptr<GlyphAtlas> g_atlas;
uint32_t g_atlasCanvas;

struct Canvas {
    uint32_t id = 0;
    int w = 0, h = 0;
    uint64_t version = 0;
    size_t shown = SIZE_MAX;  // the frame of the picture in it
    uint64_t used = 0;        // the last frame it was drawn in
};
std::unordered_map<int, Canvas> g_canvases;    // by texture
std::unordered_map<int, uint64_t> g_started;   // when a texture's animation started playing

std::vector<pengvin_mesh_vertex_t> g_verts;
std::vector<uint32_t> g_index;

bool hasMesh() { return S->size >= offsetof(pengvin_overlay_t, draw_mesh) + sizeof(void*); }

void flushMesh(uint32_t canvas) {
    if (g_emit && !g_index.empty() && hasMesh())
        S->draw_mesh(S->ctx, canvas, g_verts.data(), g_verts.size(), g_index.data(), g_index.size());
    g_verts.clear();
    g_index.clear();
}

void vertex(float x, float y, float u, float v, const Color& c) { g_verts.push_back({x, y, u, v, c.r, c.g, c.b, c.a}); }

Color lerp(const Color& a, const Color& b, float t) {
    t = std::clamp(t, 0.0f, 1.0f);
    return {a.r + (b.r - a.r) * t, a.g + (b.g - a.g) * t, a.b + (b.b - a.b) * t, a.a + (b.a - a.a) * t};
}

// ---- the glyph atlas ------------------------------------------------------------------------------------------

void atlasUpload() {
    if (!g_atlas) return;
    int first = 0, count = 0;
    g_atlas->takeDirty(&first, &count);
    if (!count) return;
    const int size = g_atlas->size();
    const uint8_t* rows = g_atlas->pixels().data() + static_cast<size_t>(first) * size * 4;
    const size_t bytes = static_cast<size_t>(count) * size * 4;
    if (g_atlasCanvas && S->canvas_update_rect(S->ctx, g_atlasCanvas, 0, static_cast<uint32_t>(first), static_cast<uint32_t>(size),
                                               static_cast<uint32_t>(count), rows, bytes, static_cast<uint32_t>(size) * 4))
        return;
    // none yet, or PengVIn let it go: a new one with all of it
    g_atlasCanvas = S->canvas_create(S->ctx, static_cast<uint32_t>(size), static_cast<uint32_t>(size));
    if (!g_atlasCanvas || !S->canvas_update(S->ctx, g_atlasCanvas, g_atlas->pixels().data(), g_atlas->pixels().size(),
                                            static_cast<uint32_t>(size) * 4)) {
        vhLogOnce("atlas canvas", "overlay: PengVIn gave no canvas for the text: text isn't drawn");
        g_atlasCanvas = 0;
    }
}

/** a text's glyphs: each line moved for ALIGN in BOXW (0: around X), the colour from TOP to BOTTOM over its height */
void glyphs(const Font& f, int key, const Layout& l, float px, float x, float y, int align, float boxW, const Color& top,
            const Color& bottom) {
    if (!g_atlas) g_atlas = std::make_unique<GlyphAtlas>();
    const float span = std::max(1.0f, l.height);
    for (size_t line = 0; line < l.lineStarts.size(); line++) {
        const size_t from = l.lineStarts[line], to = line + 1 < l.lineStarts.size() ? l.lineStarts[line + 1] : l.glyphs.size();
        const float lw = l.lineWidths[line];
        const float lx = x + (align == 1 ? (boxW - lw) / 2 : align == 2 ? boxW - lw : 0);
        for (size_t i = from; i < to; i++) {
            const Placed& p = l.glyphs[i];
            const AtlasGlyph* g = g_atlas->get(f, key, p.glyph, px);
            if (!g) {
                g_full = true;
                continue;
            }
            if (!g_emit || !g->w) continue;
            const float s = px / g->px;
            const float x0 = lx + p.x + g->x0 * s, y0 = y + p.y + g->y0 * s, x1 = x0 + g->w * s, y1 = y0 + g->h * s;
            const Color ct = lerp(top, bottom, (y0 - y) / span), cb = lerp(top, bottom, (y1 - y) / span);
            const auto base = static_cast<uint32_t>(g_verts.size());
            vertex(x0, y0, g->u0, g->v0, ct);
            vertex(x1, y0, g->u1, g->v0, ct);
            vertex(x1, y1, g->u1, g->v1, cb);
            vertex(x0, y1, g->u0, g->v1, cb);
            g_index.insert(g_index.end(), {base, base + 1, base + 2, base, base + 2, base + 3});
            if (g_verts.size() > 65000) flushMesh(g_atlasCanvas);
        }
    }
    flushMesh(g_atlasCanvas);
}

void text(const Cmd& c, float dx, float dy) {
    int key = 0;
    const Font* f = fontFor(c.i1, &key);
    if (!f) return;
    LayoutOptions o;
    o.px = textPx(c.f0, H);
    const Layout l = layout(*f, c.text, o);
    glyphs(*f, key, l, o.px, (c.x + dx) * W, (c.y + dy) * H, c.i0, 0, c.c0, c.c0);
}

void styled(const Cmd& c, float dx, float dy) {
    const VhTextStyle& s = c.style;
    int key = 0;
    const Font* f = fontFor(s.font, &key);
    if (!f || !(s.textSize > 0)) return;
    LayoutOptions o;
    o.px = textPx(s.textSize, H);
    o.tracking = s.tracking;
    o.kerning = !s.noKerning;
    o.lineSpacing = s.lineSpacing > 0 ? s.lineSpacing : 1;
    const bool box = c.w > 0;
    if (box && s.fit != VH_TEXT_ONE_LINE) o.wrap = c.w * W;
    Layout l = layout(*f, c.text, o);
    if (box && s.fit == VH_TEXT_SHRINK && c.h > 0)
        while (l.height > c.h * H && o.px > 6) o.px = std::max(6.0f, o.px * 0.92f), l = layout(*f, c.text, o);
    const int align = std::clamp(s.align, 0, 2);
    const float boxW = box ? c.w * W : 0, x = (c.x + dx) * W, y = (c.y + dy) * H;
    const Color fill = rgba(s.rgba), bottom = s.rgbaBottom ? rgba(s.rgbaBottom) : fill;
    // the outline: the text drawn around itself on rings, up to 16 pixels out
    const float ring = std::min(16.0f, std::max(0.0f, s.outline) * H);
    std::vector<std::pair<float, float>> around;
    if (ring >= 0.5f)
        for (float r : ring > 2 ? std::vector<float>{ring, ring / 2} : std::vector<float>{ring}) {
            const int n = r > 3 ? 16 : 8;
            for (int i = 0; i < n; i++) around.emplace_back(r * std::cos(6.2832f * i / n), r * std::sin(6.2832f * i / n));
        }
    if (s.shadowRgba & 0xFF) {
        const Color sh = rgba(s.shadowRgba);
        const float sx = s.shadowX * H, sy = s.shadowY * H;
        glyphs(*f, key, l, o.px, x + sx, y + sy, align, boxW, sh, sh);
        for (auto [ax, ay] : around) glyphs(*f, key, l, o.px, x + sx + ax, y + sy + ay, align, boxW, sh, sh);
    }
    if (s.outlineRgba & 0xFF) {
        const Color ol = rgba(s.outlineRgba);
        for (auto [ax, ay] : around) glyphs(*f, key, l, o.px, x + ax, y + ay, align, boxW, ol, ol);
    }
    glyphs(*f, key, l, o.px, x, y, align, boxW, fill, bottom);
}

// ---- textures -----------------------------------------------------------------------------------------------

/** the canvas with TEXTURE's FRAME (-1: as it plays) in it, made or filled now; null when it isn't ready */
Canvas* canvasFor(int texture, int frame, const Image** image) {
    const TextureView v = textureFor(texture);
    auto it = g_canvases.find(texture);
    if (!v.image) {
        // released, or let go past 64 decoded: its canvas goes too
        if (it != g_canvases.end()) S->canvas_destroy(S->ctx, it->second.id), g_canvases.erase(it);
        g_started.erase(texture);
        return nullptr;
    }
    const Image& img = *v.image;
    *image = v.image.get();
    size_t at = 0;
    if (frame >= 0) {
        at = static_cast<size_t>(frame) % img.frames.size();
    } else if (img.frames.size() > 1) {
        const uint64_t now = nowMs();
        const uint64_t start = g_started.try_emplace(texture, now).first->second;
        at = img.frameAt(now - start);
    }
    if (it == g_canvases.end() || it->second.w != img.width || it->second.h != img.height) {
        if (it != g_canvases.end()) S->canvas_destroy(S->ctx, it->second.id), g_canvases.erase(it);
        if (g_canvases.size() >= kMaxCanvases) {
            // the one drawn longest ago, not one of this frame's
            auto old = std::min_element(g_canvases.begin(), g_canvases.end(), [](auto& a, auto& b) { return a.second.used < b.second.used; });
            if (old->second.used == g_frame) {
                vhLogOnce("canvases", "overlay: more than %zu pictures in one frame: the rest aren't drawn", kMaxCanvases);
                return nullptr;
            }
            S->canvas_destroy(S->ctx, old->second.id);
            g_canvases.erase(old);
        }
        Canvas c;
        c.id = S->canvas_create(S->ctx, static_cast<uint32_t>(img.width), static_cast<uint32_t>(img.height));
        if (!c.id) {
            vhLogOnce("canvas " + std::to_string(texture), "overlay: PengVIn gave no canvas for texture %d (%d x %d)", texture, img.width, img.height);
            return nullptr;
        }
        c.w = img.width, c.h = img.height;
        it = g_canvases.emplace(texture, c).first;
    }
    Canvas& c = it->second;
    c.used = g_frame;
    if (c.version != v.version || c.shown != at) {
        const auto& px = img.frames[at];
        if (!S->canvas_update(S->ctx, c.id, px.data(), px.size(), static_cast<uint32_t>(img.width) * 4)) {
            S->canvas_destroy(S->ctx, c.id);
            g_canvases.erase(it);
            return nullptr;
        }
        c.version = v.version, c.shown = at;
    }
    return &c;
}

void image(const Cmd& c, float dx, float dy) {
    const Image* img = nullptr;
    const Canvas* cv = canvasFor(c.i0, c.i1, &img);
    if (!cv || !g_emit) return;
    const bool part = c.sw > 0 && c.sh > 0;
    const float x = (c.x + dx) * W, y = (c.y + dy) * H, w = c.w * W;
    // h <= 0 keeps the picture's (or the part's) shape
    const float h = c.h > 0 ? c.h * H : w * (part ? c.sh / c.sw : static_cast<float>(img->height) / img->width);
    if (!part) {
        S->canvas_draw(S->ctx, cv->id, x, y, w, h, c.c0.r, c.c0.g, c.c0.b, c.c0.a);
        return;
    }
    const float u0 = c.sx / img->width, v0 = c.sy / img->height, u1 = (c.sx + c.sw) / img->width, v1 = (c.sy + c.sh) / img->height;
    vertex(x, y, u0, v0, c.c0);
    vertex(x + w, y, u1, v0, c.c0);
    vertex(x + w, y + h, u1, v1, c.c0);
    vertex(x, y + h, u0, v1, c.c0);
    g_index = {0, 1, 2, 0, 2, 3};
    flushMesh(cv->id);
}

void imageAdd(const Cmd& c, float dx, float dy) {
    const Image* img = nullptr;
    const Canvas* cv = canvasFor(c.i0, -1, &img);
    if (!cv || !g_emit) return;
    // each channel times the tint's, times SS/128
    const float k = c.c0.a * 255.0f / 128.0f;
    S->canvas_draw_add(S->ctx, cv->id, (c.x + dx) * W, (c.y + dy) * H, c.w * W, c.h * H, std::min(2.0f, c.c0.r * k),
                       std::min(2.0f, c.c0.g * k), std::min(2.0f, c.c0.b * k), 1);
}

// ---- shapes -------------------------------------------------------------------------------------------------------

void shape(const std::vector<Point>& pts, const std::vector<uint32_t>& tris, const Color& c) {
    for (const Point& p : pts) vertex(p.x, p.y, 0, 0, c);
    g_index = tris;
    flushMesh(0);
}

void poly(const Cmd& c, float dx, float dy) {
    std::vector<Point> pts;
    for (size_t i = 0; i + 1 < c.pts.size(); i += 2) pts.push_back({(c.pts[i] + dx) * W, (c.pts[i + 1] + dy) * H});
    bool crossed = false;
    const auto tris = triangulate(pts, &crossed);
    if (crossed) vhLogOnce("poly crossed", "drawPoly: a polygon that crosses itself is filled as a fan on Linux, not even-odd");
    shape(pts, tris, c.c0);
}

void gradient(const Cmd& c, float dx, float dy) {
    const float x = (c.x + dx) * W, y = (c.y + dy) * H, w = c.w * W, h = c.h * H, r = c.f0 * H, line = c.f1 * H;
    const bool across = c.i0 != 0;
    if (r < 0.5f && line <= 0) {
        // [tl, tr, br, bl]
        const Color& a = c.c0;
        const Color& b = c.c1;
        const float corners[4][4] = {{a.r, a.g, a.b, a.a},
                                     {across ? b.r : a.r, across ? b.g : a.g, across ? b.b : a.b, across ? b.a : a.a},
                                     {b.r, b.g, b.b, b.a},
                                     {across ? a.r : b.r, across ? a.g : b.g, across ? a.b : b.b, across ? a.a : b.a}};
        S->rect_gradient(S->ctx, x, y, w, h, corners);
        return;
    }
    const int steps = cornerSteps(std::min(r, std::min(w, h) / 2));
    std::vector<Point> pts = roundedRect(x, y, w, h, r, steps);
    std::vector<uint32_t> tris;
    if (line > 0 && line * 2 < std::min(w, h)) {
        const auto inner = roundedRect(x + line, y + line, w - 2 * line, h - 2 * line, std::max(0.0f, r - line), steps);
        tris = band(pts.size());
        pts.insert(pts.end(), inner.begin(), inner.end());
    } else {
        tris = triangulate(pts);
    }
    for (const Point& p : pts) vertex(p.x, p.y, 0, 0, lerp(c.c0, c.c1, across ? (p.x - x) / w : (p.y - y) / h));
    g_index = tris;
    flushMesh(0);
}

// ---- the walk ---------------------------------------------------------------------------------------------------

void walk(const DrawList& list, float dx, float dy, int depth) {
    for (const Cmd& c : list.cmds) {
        switch (c.op) {
            case Op::Rect:
                if (g_emit) S->rect(S->ctx, (c.x + dx) * W, (c.y + dy) * H, c.w * W, c.h * H, c.c0.r, c.c0.g, c.c0.b, c.c0.a, 0);
                break;
            case Op::Gradient:
                if (g_emit) gradient(c, dx, dy);
                break;
            case Op::Line:
                if (g_emit)
                    S->line(S->ctx, (c.x + dx) * W, (c.y + dy) * H, (c.w + dx) * W, (c.h + dy) * H, c.c0.r, c.c0.g, c.c0.b, c.c0.a,
                            std::max(0.5f, c.f0 * H));
                break;
            case Op::Poly:
                if (g_emit) poly(c, dx, dy);
                break;
            case Op::Text: text(c, dx, dy); break;
            case Op::Styled: styled(c, dx, dy); break;
            case Op::Image: image(c, dx, dy); break;
            case Op::ImageAdd: imageAdd(c, dx, dy); break;
            case Op::ClipBegin:
                if (g_emit && g_clips < kMaxClips) S->push_clip(S->ctx, (c.x + dx) * W, (c.y + dy) * H, c.w * W, c.h * H);
                g_clips++;
                break;
            case Op::ClipEnd:
                if (g_clips > 0 && g_emit && g_clips <= kMaxClips) S->pop_clip(S->ctx);
                g_clips = std::max(0, g_clips - 1);
                break;
            case Op::Layer:
                if (c.layer && depth < kMaxDepth) walk(*c.layer, dx + c.x, dy + c.y, depth + 1);
                break;
        }
    }
}

}  // namespace

void overlayRender(const pengvin_overlay_t* surface) {
    if (!surface || surface->width <= 0 || surface->height <= 0) return;
    S = surface;
    W = surface->width, H = surface->height;
    setSize(W, H);
    g_frame++;
    const auto frame = published();
    if (!frame || frame->cmds.empty()) return;
    if (!hasMesh()) {
        vhLogOnce("old overlay", "overlay: this PengVIn's overlay has no meshes: ViceHook draws nothing");
        return;
    }
    // first the glyphs and pictures, then the drawing
    if (g_atlas && g_atlas->used() > 0.9f) g_atlas->reset();
    for (int pass = 0; pass < 2; pass++) {
        g_emit = false, g_full = false, g_clips = 0;
        walk(*frame, 0, 0, 0);
        if (!g_full) break;
        g_atlas->reset();  // full halfway: empty, and once more
    }
    atlasUpload();
    g_emit = true, g_clips = 0;
    walk(*frame, 0, 0, 0);
    // clips left open end with the frame
    for (; g_clips > 0; g_clips--)
        if (g_clips <= kMaxClips) S->pop_clip(S->ctx);
    g_verts.clear();
    g_index.clear();
}
