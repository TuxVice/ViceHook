// The overlay's exports (docs/PLUGINS.md "Overlay drawing"). A drawing call from any thread lands in the frame being
// built, or in the layer its thread records; the tick publishes the frame, and PengVIn's HUD thread paints the frame
// published last (overlay/render.cpp). Places are fractions of the window, as on Windows.
//
// What differs from Windows: text is drawn with ViceHook's own fonts (the Noto faces in fonts/) in place of Segoe UI,
// Impact, Bahnschrift and Georgia; a mask clips to the box its grid lets through; drawBlur draws its tint alone; a text
// style's shadow is not softened; and the game's own pictures (game-preview:, game-picture:) and fonts (drawGameText)
// are not there, so drawGameText draws in the style's own font.
#include "core/paths.h"
#include "core/strings.h"
#include "core/vicehook.h"
#include "host/host.h"
#include "overlay/overlay.h"

#include <algorithm>
#include <atomic>
#include <condition_variable>
#include <cstring>
#include <deque>
#include <filesystem>
#include <mutex>
#include <thread>
#include <vector>

namespace fs = std::filesystem;
using namespace vh::overlay;

namespace {

// ---- the frame and the layers ------------------------------------------------------------------------------------

std::mutex g_lock;  // g_building, g_published, g_layers
DrawList g_building;
std::shared_ptr<const DrawList> g_published = std::make_shared<DrawList>();
std::vector<std::shared_ptr<const DrawList>> g_layers(1);  // by number, 0 unused; null for a free one
constexpr size_t kMaxLayers = 1024, kMaxLayerCalls = 65536, kMaxFrameCalls = 262144;

// the layer this thread records, and its calls so far
thread_local int t_layer;
thread_local DrawList t_recording;

std::atomic<float> g_width{0}, g_height{0};

/** add a call to this thread's layer, or to the frame */
void add(Cmd&& c) {
    if (t_layer) {
        if (t_recording.cmds.size() < kMaxLayerCalls) t_recording.cmds.push_back(std::move(c));
        return;
    }
    std::lock_guard<std::mutex> lock(g_lock);
    if (g_building.cmds.size() < kMaxFrameCalls) g_building.cmds.push_back(std::move(c));
}

/** the list calls go to on this thread, for the clips and masks: the caller holds g_lock when it is the frame */
template <typename F>
void withList(F&& f) {
    if (t_layer) return f(t_recording);
    std::lock_guard<std::mutex> lock(g_lock);
    f(g_building);
}

// ---- fonts ----------------------------------------------------------------------------------------------------------

struct FontSlot {
    std::string key;  // the file, or the file and face
    std::string file;
    int face = 0;
    Font font;
    bool tried = false, ok = false;
};

std::mutex g_fontLock;
std::deque<FontSlot> g_fonts;  // 0 to 5 bundled, then createFont's (number 64 + i - 6); never moved or freed
constexpr const char* kBundled[6] = {"NotoSans-SemiBold.ttf",       "NotoSans-ExtraCondensedBlack.ttf",
                                     "NotoSans-CondensedBold.ttf",  "NotoSans-SemiCondensedSemiBold.ttf",
                                     "NotoSans-Light.ttf",          "NotoSerif-Regular.ttf"};
constexpr int kMaxFonts = 64;

/** a slot's font, loaded the first time; g_fontLock held */
const Font* loaded(FontSlot& s) {
    if (!s.tried) {
        s.tried = true;
        auto bytes = readFile(s.file, 64u << 20);
        s.ok = bytes && s.font.load(std::move(*bytes), s.face);
        if (!s.ok) vhLog("overlay: the font %s didn't load", s.file.c_str());
    }
    return s.ok ? &s.font : nullptr;
}

void fontsInit() {
    if (!g_fonts.empty()) return;
    for (const char* f : kBundled) {
        FontSlot& s = g_fonts.emplace_back();
        s.file = vh::paths::fonts() + "/" + f;
        s.key = s.file;
    }
}

/** the installed fonts' files, for a family by its name */
std::vector<std::string> systemFontFiles() {
    std::vector<std::string> dirs = {"/usr/share/fonts", "/usr/local/share/fonts"};
    if (const char* home = getenv("HOME")) dirs.push_back(std::string(home) + "/.local/share/fonts"), dirs.push_back(std::string(home) + "/.fonts");
    if (const char* xdg = getenv("XDG_DATA_HOME")) dirs.push_back(std::string(xdg) + "/fonts");
    std::vector<std::string> out;
    for (const auto& d : dirs) {
        std::error_code e;
        for (fs::recursive_directory_iterator it(d, fs::directory_options::skip_permission_denied, e), end; !e && it != end; it.increment(e)) {
            const std::string ext = vh::lower(it->path().extension().string());
            if (ext == ".ttf" || ext == ".otf" || ext == ".ttc") out.push_back(it->path().string());
        }
    }
    return out;
}

std::string squash(std::string_view s) {
    std::string out;
    for (char c : s)
        if (c != ' ' && c != '-' && c != '_') out += static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
    return out;
}

/**
 * the bundled face that stands in for a windows family, as the bundled fonts 0 to 5 stand in for drawTextFont's
 *
 * @param family the family's name, any case and spacing
 * @param weight 1 to 999
 *
 * @returns {int} the bundled font's number, -1 for a family that isn't windows'
 */
int bundledFor(const std::string& family, int weight) {
    enum { kSans = 0, kBlack = 1, kCondensed = 2, kSemiCondensed = 3, kLight = 4, kSerif = 5 };
    const std::string f = squash(family);
    // the names that say their own cut first: "segoe ui light" is light whatever weight is asked
    static const std::pair<const char*, int> kCuts[] = {
        {"bahnschriftsemiboldsemiconden", kSemiCondensed}, {"bahnschriftsemicondensed", kSemiCondensed},
        {"bahnschriftcondensed", kCondensed}, {"bahnschriftlight", kLight}, {"segoeuilight", kLight},
        {"segoeuisemilight", kLight}, {"segoeuiblack", kBlack}, {"arialblack", kBlack}, {"arialnarrow", kSemiCondensed},
        {"impact", kBlack}};
    for (const auto& [name, font] : kCuts)
        if (f == name) return font;
    static const char* const kSansFamilies[] = {"segoeui", "segoeuisemibold", "segoeuibold", "arial", "calibri",
                                                "tahoma", "verdana", "microsoftsansserif", "trebuchetms"};
    static const char* const kSerifFamilies[] = {"georgia", "timesnewroman", "cambria", "palatinolinotype"};
    for (const char* name : kSerifFamilies)
        if (f == name) return kSerif;
    for (const char* name : kSansFamilies)
        if (f == name) return weight <= 350 ? kLight : weight >= 850 ? kBlack : kSans;
    if (f == "bahnschrift") return weight <= 350 ? kLight : weight <= 600 ? kSemiCondensed : kCondensed;
    return -1;
}

/** the installed file and face nearest to a family, weight and italic; "" for none */
std::string findFamily(const std::string& family, int weight, bool italic, int* face) {
    static const std::vector<std::string> files = systemFontFiles();
    const std::string want = squash(family);
    const std::string first = squash(family.substr(0, family.find(' ')));
    std::vector<std::string> candidates;
    for (const auto& f : files)
        if (squash(vh::paths::fileName(f)).find(want) != std::string::npos) candidates.push_back(f);
    if (candidates.empty())
        for (const auto& f : files)
            if (squash(vh::paths::fileName(f)).find(first) != std::string::npos) candidates.push_back(f);
    std::string best;
    int bestScore = INT32_MAX;
    for (const auto& f : candidates) {
        auto bytes = readFile(f, 64u << 20);
        if (!bytes) continue;
        for (int i = 0; i < 16; i++) {
            Font font;
            if (!font.load(*bytes, i)) break;
            if (squash(font.family()) != want) continue;
            const int score = std::abs(font.weight() - weight) + (font.italic() != italic ? 1000 : 0);
            if (score < bestScore) bestScore = score, best = f, *face = i;
        }
    }
    return best;
}

// ---- text styles ------------------------------------------------------------------------------------------------

std::mutex g_styleLock;
std::vector<VhTextStyle> g_styles;

bool styleOf(int id, VhTextStyle* out) {
    std::lock_guard<std::mutex> lock(g_styleLock);
    if (id < 0 || id >= static_cast<int>(g_styles.size())) return false;
    *out = g_styles[static_cast<size_t>(id)];
    return true;
}

// ---- textures ---------------------------------------------------------------------------------------------------

struct TextureEntry {
    std::string path;  // "" for one made from pixels
    std::shared_ptr<const Image> image;
    uint64_t version = 1;
    uint64_t wanted = 0;  // the last time it was drawn, for which decoded ones to let go
    bool failed = false, queued = false;
};

std::mutex g_texLock;
std::vector<TextureEntry> g_textures;
constexpr size_t kMaxDecoded = 64, kMaxTextures = 4096;

// the decoding worker
std::mutex g_workLock;
std::condition_variable g_work;
std::deque<int> g_queue;
std::thread g_worker;
bool g_stopping;

/** past 64 decoded files, those drawn longest ago let go of their pixels; g_texLock held */
void trimDecoded() {
    std::vector<TextureEntry*> decoded;
    for (auto& t : g_textures)
        if (t.image && !t.path.empty()) decoded.push_back(&t);
    if (decoded.size() <= kMaxDecoded) return;
    std::sort(decoded.begin(), decoded.end(), [](auto* a, auto* b) { return a->wanted < b->wanted; });
    for (size_t i = 0; i + kMaxDecoded < decoded.size(); i++) decoded[i]->image.reset(), decoded[i]->version++;
}

void workerMain() {
    for (;;) {
        int id;
        std::string path;
        {
            std::unique_lock<std::mutex> lock(g_workLock);
            g_work.wait(lock, [] { return g_stopping || !g_queue.empty(); });
            if (g_stopping) return;
            id = g_queue.front();
            g_queue.pop_front();
        }
        {
            std::lock_guard<std::mutex> lock(g_texLock);
            path = g_textures[static_cast<size_t>(id)].path;
        }
        auto bytes = readFile(path);
        std::optional<Image> img = bytes ? decode(*bytes) : std::nullopt;
        if (img && (img->width > 8192 || img->height > 8192)) {
            vhLog("overlay: %s is %d x %d, over the 8192 pixels a side the overlay takes", path.c_str(), img->width, img->height);
            img.reset();
        }
        if (!img) vhLog("overlay: %s couldn't be read as a picture", path.c_str());
        std::lock_guard<std::mutex> lock(g_texLock);
        TextureEntry& t = g_textures[static_cast<size_t>(id)];
        t.queued = false;
        t.failed = !img;
        if (img) t.image = std::make_shared<const Image>(std::move(*img)), t.version++;
        trimDecoded();
    }
}

void queueDecode(int id) {
    std::lock_guard<std::mutex> lock(g_workLock);
    if (g_stopping) return;
    if (!g_worker.joinable()) g_worker = std::thread(workerMain);
    g_queue.push_back(id);
    g_work.notify_one();
}

/** a texture by its number; g_texLock held */
TextureEntry* textureAt(int id) {
    return id >= 0 && id < static_cast<int>(g_textures.size()) ? &g_textures[static_cast<size_t>(id)] : nullptr;
}

}  // namespace

// ---- what the painter asks for --------------------------------------------------------------------------------

namespace vh::overlay {

std::shared_ptr<const DrawList> published() {
    std::lock_guard<std::mutex> lock(g_lock);
    return g_published;
}

const Font* fontFor(int id, int* key) {
    std::lock_guard<std::mutex> lock(g_fontLock);
    fontsInit();
    const int slot = id >= 64 && id - 64 + 6 < static_cast<int>(g_fonts.size()) ? id - 64 + 6 : id >= 0 && id < 6 ? id : 0;
    const Font* f = loaded(g_fonts[static_cast<size_t>(slot)]);
    if (!f && slot) f = loaded(g_fonts[0]), id = 0;
    if (key) *key = f == &g_fonts[0].font ? 0 : slot;
    return f;
}

float textPx(float size, float height) { return std::max(6.0f, size * height); }

TextureView textureFor(int id) {
    bool queue = false;
    TextureView v;
    {
        std::lock_guard<std::mutex> lock(g_texLock);
        TextureEntry* t = textureAt(id);
        if (!t) return v;
        t->wanted = nowMs();
        if (!t->image && !t->failed && !t->queued && !t->path.empty()) queue = t->queued = true;
        v.image = t->image;
        v.version = t->version;
    }
    if (queue) queueDecode(id);
    return v;
}

void setSize(float w, float h) {
    g_width = w;
    g_height = h;
}

}  // namespace vh::overlay

void overlayTick() {
    std::lock_guard<std::mutex> lock(g_lock);
    auto frame = std::make_shared<DrawList>();
    frame->cmds.swap(g_building.cmds);
    g_building.open.clear();
    g_published = std::move(frame);
}

void overlayDrop(HMODULE) {
    // textures, fonts, styles and layers hold no code of the plugin's: they stay, as on windows
}

void overlayLayerStop() {
    if (t_layer) layerEnd();
}

void overlayStop() {
    {
        std::lock_guard<std::mutex> lock(g_workLock);
        g_stopping = true;
        g_work.notify_all();
    }
    if (g_worker.joinable()) g_worker.join();
}

bool overlaySize(float* w, float* h) {
    *w = g_width;
    *h = g_height;
    return *w > 0 && *h > 0;
}

// ---- the exports --------------------------------------------------------------------------------------------------

VH_API void drawRect(float x, float y, float w, float h, uint32_t color) {
    if (!(color & 0xFF) || !usable({x, y, w, h})) return;
    Cmd c{Op::Rect};
    c.x = x, c.y = y, c.w = w, c.h = h, c.c0 = rgba(color);
    add(std::move(c));
}

VH_API void drawText(const char* utf8, float x, float y, float size, uint32_t color, int align) {
    drawTextFont(utf8, x, y, size, color, align, 0);
}

VH_API void drawTextFont(const char* utf8, float x, float y, float size, uint32_t color, int align, int font) {
    if (!utf8 || !*utf8 || !(color & 0xFF) || !usable({x, y, size}) || size <= 0) return;
    Cmd c{Op::Text};
    c.text = utf8, c.x = x, c.y = y, c.f0 = size, c.c0 = rgba(color), c.i0 = std::clamp(align, 0, 2), c.i1 = font;
    add(std::move(c));
}

VH_API float getTextWidth(const char* utf8, float size) { return getTextWidthFont(utf8, size, 0); }

VH_API float getTextWidthFont(const char* utf8, float size, int font) {
    float w = 0, h = 0;
    if (!utf8 || !*utf8 || !overlaySize(&w, &h) || !(size > 0) || !usable({size})) return 0;
    const Font* f = fontFor(font);
    if (!f) return 0;
    LayoutOptions o;
    o.px = textPx(size, h);
    return layout(*f, utf8, o).width / w;
}

VH_API float getTextHeight(const char* utf8, float size, int font) {
    float w = 0, h = 0;
    if (!utf8 || !*utf8 || !overlaySize(&w, &h) || !(size > 0) || !usable({size})) return 0;
    const Font* f = fontFor(font);
    if (!f) return 0;
    LayoutOptions o;
    o.px = textPx(size, h);
    return layout(*f, utf8, o).height / h;
}

VH_API int createTexture(const char* utf8Path) {
    if (!utf8Path || !*utf8Path) return -1;
    const std::string_view p = utf8Path;
    if (p.starts_with("game-preview:") || p.starts_with("game-picture:")) {
        vhLogOnce("game pictures", "createTexture: the game's own pictures (%.*s) are not in the Linux port yet",
                  static_cast<int>(p.find(':')), utf8Path);
        return -1;
    }
    const std::string path = vh::paths::resolve(p);
    std::error_code e;
    if (!fs::is_regular_file(path, e)) {
        vhLog("createTexture: no file %s", path.c_str());
        return -1;
    }
    std::lock_guard<std::mutex> lock(g_texLock);
    for (size_t i = 0; i < g_textures.size(); i++)
        if (g_textures[i].path == path) return static_cast<int>(i);
    if (g_textures.size() >= kMaxTextures) return -1;
    g_textures.push_back(TextureEntry{path});
    return static_cast<int>(g_textures.size() - 1);
}

VH_API int createTextureFromPixels(const uint32_t* bgra, int width, int height) {
    if (!bgra || width <= 0 || height <= 0 || width > 8192 || height > 8192) return -1;
    Image img;
    img.width = width, img.height = height;
    img.frames.push_back(fromPremultipliedBgra(bgra, static_cast<size_t>(width) * height));
    img.delays.push_back(0);
    std::lock_guard<std::mutex> lock(g_texLock);
    if (g_textures.size() >= kMaxTextures) return -1;
    TextureEntry t;
    t.image = std::make_shared<const Image>(std::move(img));
    g_textures.push_back(std::move(t));
    return static_cast<int>(g_textures.size() - 1);
}

VH_API BOOL setTexturePixels(int texture, const uint32_t* bgra, int width, int height) {
    if (!bgra || width <= 0 || height <= 0 || width > 8192 || height > 8192) return FALSE;
    Image img;
    img.width = width, img.height = height;
    img.frames.push_back(fromPremultipliedBgra(bgra, static_cast<size_t>(width) * height));
    img.delays.push_back(0);
    std::lock_guard<std::mutex> lock(g_texLock);
    TextureEntry* t = textureAt(texture);
    if (!t || !t->path.empty()) return FALSE;
    t->image = std::make_shared<const Image>(std::move(img));
    t->version++;
    return TRUE;
}

namespace {

/** an image call: TEXTURE's FRAME (-1 as it plays), the part SX SY SW SH (SW 0: all), into x y w h */
void addImage(int texture, int frame, float sx, float sy, float sw, float sh, float x, float y, float w, float h, Color tint) {
    if (texture < 0 || frame < -1 || !usable({x, y, w, h, sx, sy, sw, sh}) || w <= 0 || tint.a <= 0) return;
    Cmd c{Op::Image};
    c.i0 = texture, c.i1 = frame, c.x = x, c.y = y, c.w = w, c.h = h, c.sx = sx, c.sy = sy, c.sw = sw, c.sh = sh, c.c0 = tint;
    add(std::move(c));
}

}  // namespace

VH_API void drawImage(int texture, float x, float y, float w, float h, float opacity) {
    addImage(texture, -1, 0, 0, 0, 0, x, y, w, h, {1, 1, 1, std::clamp(opacity, 0.0f, 1.0f)});
}

VH_API void drawImageFrame(int texture, int frame, float x, float y, float w, float h, float opacity) {
    if (frame < 0) return;
    addImage(texture, frame, 0, 0, 0, 0, x, y, w, h, {1, 1, 1, std::clamp(opacity, 0.0f, 1.0f)});
}

VH_API void drawImagePart(int texture, float sx, float sy, float sw, float sh, float x, float y, float w, float h, float opacity) {
    if (!(sw > 0) || !(sh > 0)) return;
    addImage(texture, -1, sx, sy, sw, sh, x, y, w, h, {1, 1, 1, std::clamp(opacity, 0.0f, 1.0f)});
}

VH_API void drawImagePartSdf(int texture, float sx, float sy, float sw, float sh, float x, float y, float w, float h, uint32_t color, float spread) {
    if (!(sw > 0) || !(sh > 0) || !(h > 0)) return;
    vhLogOnce("sdf", "drawImagePartSdf: drawn as the picture's part, tinted: the overlay has no distance field shader on Linux");
    addImage(texture, -1, sx, sy, sw, sh, x, y, w, h, rgba(color));
}

VH_API void drawImageAdd(int texture, float x, float y, float w, float h, uint32_t tint) {
    if (texture < 0 || !usable({x, y, w, h}) || w <= 0 || h <= 0) return;
    Cmd c{Op::ImageAdd};
    c.i0 = texture, c.x = x, c.y = y, c.w = w, c.h = h, c.c0 = rgba(tint);
    add(std::move(c));
}

VH_API BOOL getImageInfo(int texture, int* width, int* height, int* frames, int* durationMs) {
    std::string path;
    {
        std::lock_guard<std::mutex> lock(g_texLock);
        TextureEntry* t = textureAt(texture);
        if (!t) return FALSE;
        if (t->image) {
            if (width) *width = t->image->width;
            if (height) *height = t->image->height;
            if (frames) *frames = static_cast<int>(t->image->frames.size());
            if (durationMs) *durationMs = t->image->duration;
            return TRUE;
        }
        path = t->path;
    }
    // not decoded yet: the file's header
    int w = 0, h = 0;
    const auto bytes = path.empty() ? std::nullopt : readFile(path);
    if (!bytes || !probe(*bytes, &w, &h)) return FALSE;
    if (width) *width = w;
    if (height) *height = h;
    if (frames) *frames = 1;
    if (durationMs) *durationMs = 0;
    return TRUE;
}

VH_API void preloadTextures(const int* ids, int n) {
    if (!ids || n <= 0) return;
    for (int i = 0; i < n && i < 64; i++) textureFor(ids[i]);
}

VH_API void releaseTexture(int texture) {
    std::lock_guard<std::mutex> lock(g_texLock);
    TextureEntry* t = textureAt(texture);
    if (!t || t->path.empty() || !t->image) return;
    t->image.reset();
    t->version++;
}

VH_API void showNotification(const char* utf8) {
    if (!utf8 || !*utf8) return;
    vh::host::api->toast(vh::host::api->ctx, vh::host::utf8(utf8), 5000);
}

VH_API void drawPoly(const float* xy, int n, uint32_t color) {
    if (!xy || n < 3 || n > 64 || !(color & 0xFF)) return;
    Cmd c{Op::Poly};
    c.pts.assign(xy, xy + 2 * n);
    for (float f : c.pts)
        if (!usable({f})) return;
    c.c0 = rgba(color);
    add(std::move(c));
}

VH_API void drawLine(float x1, float y1, float x2, float y2, float width, uint32_t color) {
    if (!(color & 0xFF) || !usable({x1, y1, x2, y2, width})) return;
    Cmd c{Op::Line};
    c.x = x1, c.y = y1, c.w = x2, c.h = y2, c.f0 = std::max(0.0f, width), c.c0 = rgba(color);
    add(std::move(c));
}

VH_API void beginMask(const uint8_t* alpha, int w, int h) {
    float box[4];
    const bool ok = w >= 1 && w <= 512 && h >= 1 && h <= 512 && maskBounds(alpha, w, h, box);
    if (ok) vhLogOnce("masks", "beginMask: a mask clips to the box its grid lets through on Linux, with no soft edges");
    withList([&](DrawList& l) {
        l.open.push_back(ok ? 'm' : 'n');
        if (!ok) return;
        Cmd c{Op::ClipBegin};
        c.x = box[0], c.y = box[1], c.w = box[2], c.h = box[3];
        l.cmds.push_back(std::move(c));
    });
}

VH_API void endMask() {
    withList([](DrawList& l) {
        if (l.open.empty() || l.open.back() == 'c') return;
        if (l.open.back() == 'm') l.cmds.push_back(Cmd{Op::ClipEnd});
        l.open.pop_back();
    });
}

VH_API void clipBegin(float x, float y, float w, float h) {
    const bool ok = usable({x, y, w, h});
    withList([&](DrawList& l) {
        // one that isn't usable clips nothing and still takes its clipEnd
        Cmd c{Op::ClipBegin};
        if (ok) c.x = x, c.y = y, c.w = w, c.h = h;
        else c.x = -1e5f, c.y = -1e5f, c.w = 2e5f, c.h = 2e5f;
        l.open.push_back('c');
        l.cmds.push_back(std::move(c));
    });
}

VH_API void clipEnd() {
    withList([](DrawList& l) {
        // the innermost clip still open, and a mask opened inside it
        if (std::find(l.open.begin(), l.open.end(), 'c') == l.open.end()) return;
        while (!l.open.empty()) {
            const char k = l.open.back();
            l.open.pop_back();
            if (k != 'n') l.cmds.push_back(Cmd{Op::ClipEnd});
            if (k == 'c') break;
        }
    });
}

VH_API int createFont(const char* utf8PathOrFamily, int weight, BOOL italic) {
    if (!utf8PathOrFamily || !*utf8PathOrFamily || weight < 0 || weight > 999) return -1;
    const std::string what = utf8PathOrFamily;
    const std::string ext = vh::lower(fs::path(what).extension().string());
    const bool file = what.find('/') != std::string::npos || what.find('\\') != std::string::npos || ext == ".ttf" ||
                      ext == ".otf" || ext == ".ttc";
    std::string path;
    int face = 0;
    if (file) {
        path = vh::paths::resolve(what);
    } else if (const int bundled = bundledFor(what, weight ? weight : 400); bundled >= 0) {
        // a windows family: its bundled stand-in, whatever is installed, so text looks the same on every machine
        path = vh::paths::fonts() + "/" + kBundled[bundled];
    } else {
        path = findFamily(what, weight ? weight : 400, italic != FALSE, &face);
        if (path.empty()) return vhLog("createFont: no installed font of the family \"%s\"", what.c_str()), -1;
    }
    const std::string key = path + "#" + std::to_string(face) + "#" + std::to_string(weight) + (italic ? "i" : "");
    std::lock_guard<std::mutex> lock(g_fontLock);
    fontsInit();
    for (size_t i = 6; i < g_fonts.size(); i++)
        if (g_fonts[i].key == key) return static_cast<int>(64 + i - 6);
    if (g_fonts.size() - 6 >= kMaxFonts) return vhLog("createFont: 64 fonts made already"), -1;
    FontSlot& s = g_fonts.emplace_back();
    s.key = key, s.file = path, s.face = face;
    if (!loaded(s)) {
        g_fonts.pop_back();
        return vhLog("createFont: %s is not a TrueType or OpenType font", path.c_str()), -1;
    }
    if (file && weight && std::abs(s.font.weight() - weight) > 100)
        vhLogOnce("font weight " + path, "createFont: %s has weight %d, not %d: drawn as it is", path.c_str(), s.font.weight(), weight);
    return static_cast<int>(64 + g_fonts.size() - 1 - 6);
}

VH_API int textStyleCreate(const VhTextStyle* style) {
    if (!style || style->size < 8) return -1;
    VhTextStyle s{};
    std::memcpy(&s, style, std::min<size_t>(style->size, sizeof(VhTextStyle)));
    s.size = sizeof(VhTextStyle);
    std::lock_guard<std::mutex> lock(g_styleLock);
    for (size_t i = 0; i < g_styles.size(); i++)
        if (std::memcmp(&g_styles[i], &s, sizeof(s)) == 0) return static_cast<int>(i);
    if (g_styles.size() >= 256) return -1;
    g_styles.push_back(s);
    return static_cast<int>(g_styles.size() - 1);
}

VH_API void drawTextStyled(const char* utf8, float x, float y, float w, float h, int style) {
    VhTextStyle s;
    if (!utf8 || !*utf8 || !usable({x, y, w, h}) || !styleOf(style, &s)) return;
    if (s.shadowRgba && s.shadowBlur > 0) vhLogOnce("shadow blur", "drawTextStyled: a shadow is not softened on Linux");
    Cmd c{Op::Styled};
    c.text = utf8, c.x = x, c.y = y, c.w = w, c.h = h, c.style = s;
    add(std::move(c));
}

VH_API void drawGameText(const char* font, const char* utf8, float x, float y, float w, float h, int style) {
    vhLogOnce("game text", "drawGameText: the game's own fonts are not in the Linux port yet: drawn in the style's font");
    drawTextStyled(utf8, x, y, w, h, style);
}

VH_API int layerBegin(int layer) {
    if (t_layer) return -1;
    std::lock_guard<std::mutex> lock(g_lock);
    if (layer == 0) {
        auto free = std::find(g_layers.begin() + 1, g_layers.end(), nullptr);
        if (free == g_layers.end()) {
            if (g_layers.size() > kMaxLayers) return -1;
            g_layers.push_back(nullptr);
            free = g_layers.end() - 1;
        }
        layer = static_cast<int>(free - g_layers.begin());
        *free = std::make_shared<DrawList>();
    } else if (layer < 0 || layer >= static_cast<int>(g_layers.size()) || !g_layers[static_cast<size_t>(layer)]) {
        return -1;
    }
    t_layer = layer;
    t_recording = DrawList{};
    return layer;
}

VH_API void layerEnd() {
    if (!t_layer) return;
    const int layer = t_layer;
    t_layer = 0;
    // clips and masks left open end with the layer
    for (char k : t_recording.open)
        if (k != 'n') t_recording.cmds.push_back(Cmd{Op::ClipEnd});
    t_recording.open.clear();
    std::lock_guard<std::mutex> lock(g_lock);
    auto& slot = g_layers[static_cast<size_t>(layer)];
    if (!slot) return;  // freed while it was recorded
    if (!sameCalls(*slot, t_recording)) slot = std::make_shared<DrawList>(std::move(t_recording));
    t_recording = DrawList{};
}

VH_API void layerDraw(int layer, float dx, float dy) {
    if (!usable({dx, dy})) return;
    std::shared_ptr<const DrawList> l;
    {
        std::lock_guard<std::mutex> lock(g_lock);
        if (layer <= 0 || layer >= static_cast<int>(g_layers.size())) return;
        l = g_layers[static_cast<size_t>(layer)];
    }
    if (!l || layer == t_layer) return;
    Cmd c{Op::Layer};
    c.layer = std::move(l), c.x = dx, c.y = dy;
    add(std::move(c));
}

VH_API void layerFree(int layer) {
    std::lock_guard<std::mutex> lock(g_lock);
    if (layer > 0 && layer < static_cast<int>(g_layers.size())) g_layers[static_cast<size_t>(layer)].reset();
}

VH_API void drawBlur(float x, float y, float w, float h, float strength, uint32_t tint) {
    vhLogOnce("blur", "drawBlur: the game's picture isn't blurred on Linux: only the tint is drawn");
    if (w > 0 && h > 0) drawRect(x, y, w, h, tint);
}

VH_API void drawGradient(float x, float y, float w, float h, uint32_t from, uint32_t to, int across, float radius, float line) {
    if (!usable({x, y, w, h, radius, line}) || !(w > 0) || !(h > 0) || (!(from & 0xFF) && !(to & 0xFF))) return;
    Cmd c{Op::Gradient};
    c.x = x, c.y = y, c.w = w, c.h = h, c.c0 = rgba(from), c.c1 = rgba(to), c.i0 = across != 0, c.f0 = std::max(0.0f, radius),
    c.f1 = std::max(0.0f, line);
    add(std::move(c));
}

VH_API BOOL gameInView() { return vh::host::api->input.window_focused() ? TRUE : FALSE; }

VH_API BOOL getWindowSize(int* width, int* height) {
    float w = 0, h = 0;
    const bool known = overlaySize(&w, &h);
    if (width) *width = known ? static_cast<int>(w) : 0;
    if (height) *height = known ? static_cast<int>(h) : 0;
    return known ? TRUE : FALSE;
}
