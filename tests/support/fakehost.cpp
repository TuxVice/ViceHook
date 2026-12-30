#include "support/fakehost.h"

#include <sys/mman.h>
#include <ucontext.h>

#include <csetjmp>
#include <csignal>
#include <cstring>
#include <memory>
#include <string>
#include <vector>

namespace fake {

namespace {

pengvin_host_api_t g_api{};
std::string g_modDir, g_dataDir, g_modId = "vicehook";
std::vector<std::string> g_log, g_toasts;
uint64_t g_frame;

// ---- fibers -------------------------------------------------------------------------------------------------------

struct Fiber {
    uint64_t id;
    ucontext_t ctx{};
    std::vector<char> stack;
    pengvin_fiber_fn entry;
    uintptr_t user;
    uint64_t wakeFrame = 0;
    bool done = false;
};

std::vector<std::unique_ptr<Fiber>> g_fibers;
Fiber* g_current;
ucontext_t g_scheduler;
uint64_t g_nextFiber = 1;

void trampoline(unsigned hi, unsigned lo) {
    auto* f = reinterpret_cast<Fiber*>((static_cast<uintptr_t>(hi) << 32) | lo);
    f->entry(f->user);
    f->done = true;
    swapcontext(&f->ctx, &g_scheduler);
}

uint64_t fiberSpawn(uintptr_t, pengvin_fiber_fn entry, uintptr_t user) {
    auto f = std::make_unique<Fiber>();
    f->id = g_nextFiber++;
    f->entry = entry;
    f->user = user;
    f->stack.resize(1 << 20);
    getcontext(&f->ctx);
    f->ctx.uc_stack.ss_sp = f->stack.data();
    f->ctx.uc_stack.ss_size = f->stack.size();
    f->ctx.uc_link = &g_scheduler;
    const auto p = reinterpret_cast<uintptr_t>(f.get());
    makecontext(&f->ctx, reinterpret_cast<void (*)()>(trampoline), 2, static_cast<unsigned>(p >> 32), static_cast<unsigned>(p));
    g_fibers.push_back(std::move(f));
    return g_fibers.back()->id;
}

bool fiberCancel(uintptr_t, uint64_t id) {
    for (auto& f : g_fibers)
        if (f->id == id && f.get() != g_current) {
            f->done = true;
            return true;
        }
    return false;
}

bool fiberWait(uintptr_t, double ms) {
    Fiber* f = g_current;
    if (!f) return false;
    // a frame is 16 ms: 0 waits for the next one
    f->wakeFrame = g_frame + 1 + static_cast<uint64_t>(ms / 16);
    swapcontext(&f->ctx, &g_scheduler);
    return true;
}

// ---- natives ------------------------------------------------------------------------------------------------------

constexpr uint64_t kPlayerPedId = 0x6471F11FF69D8A77ull, kEntityCoords = 0x6C660BB25792A0F9ull;

bool nativeExists(uint64_t) { return true; }

bool nativeInvoke(uint64_t hash, const uint64_t*, size_t, uint64_t* results, size_t cap) {
    std::memset(results, 0, cap * sizeof(uint64_t));
    if (hash == kPlayerPedId) results[0] = 7, results[1] = 9;
    if (hash == kEntityCoords) {
        const float v[4] = {1, 2, 3, 0};
        std::memcpy(results, v, sizeof(v));
    }
    return true;
}

bool onScriptThread() { return true; }

// ---- memory, regions and the guard -------------------------------------------------------------------------------

bool memRead(uintptr_t addr, uint8_t* out, size_t len) { return std::memcpy(out, reinterpret_cast<void*>(addr), len), true; }
bool memWrite(uintptr_t addr, const uint8_t* data, size_t len) { return std::memcpy(reinterpret_cast<void*>(addr), data, len), true; }
bool memReadable(uintptr_t, size_t) { return true; }
uintptr_t tlsBlock() { return 0; }

// a real guard, as PengVIn's: a fault jumps back to the innermost guard of its thread
thread_local sigjmp_buf* g_guard;
thread_local int g_guardSignal;

void onFault(int sig) {
    if (!g_guard) {
        signal(sig, SIG_DFL);
        raise(sig);
        return;
    }
    g_guardSignal = sig;
    siglongjmp(*g_guard, 1);
}

bool runGuarded(uintptr_t, pengvin_guarded_fn fn, uintptr_t arg, uint32_t* outSignal, uintptr_t*) {
    static const bool installed = [] {
        struct sigaction sa{};
        sa.sa_handler = onFault;
        sa.sa_flags = SA_NODEFER;
        for (const int s : {SIGSEGV, SIGBUS, SIGILL, SIGFPE}) sigaction(s, &sa, nullptr);
        return true;
    }();
    (void)installed;
    sigjmp_buf here;
    sigjmp_buf* const outer = g_guard;
    if (sigsetjmp(here, 1)) {
        g_guard = outer;
        if (outSignal) *outSignal = static_cast<uint32_t>(g_guardSignal);
        return false;
    }
    g_guard = &here;
    fn(arg);
    g_guard = outer;
    return true;
}

// ---- code near the title ------------------------------------------------------------------------------------------

struct Block {
    uintptr_t base;
    size_t len;
};
std::vector<Block> g_blocks;

int protOf(uint32_t access) {
    return access == 0x40 ? PROT_READ | PROT_WRITE | PROT_EXEC : access == 0x20 ? PROT_READ | PROT_EXEC : PROT_READ | PROT_WRITE;
}

const Block* blockAt(uintptr_t a, size_t n) {
    for (const Block& b : g_blocks)
        if (a >= b.base && a + n <= b.base + b.len) return &b;
    return nullptr;
}

uintptr_t nearAlloc(uintptr_t, size_t len, uint32_t access) {
    len = (len + 0xFFF) & ~size_t{0xFFF};
    void* p = mmap(nullptr, len, protOf(access), MAP_PRIVATE | MAP_ANONYMOUS, -1, 0);
    if (p == MAP_FAILED) return 0;
    g_blocks.push_back({reinterpret_cast<uintptr_t>(p), len});
    return reinterpret_cast<uintptr_t>(p);
}

bool nearProtect(uintptr_t, uintptr_t addr, size_t len, uint32_t access) {
    return blockAt(addr, len) && mprotect(reinterpret_cast<void*>(addr & ~uintptr_t{0xFFF}), len + (addr & 0xFFF), protOf(access)) == 0;
}

bool nearFree(uintptr_t, uintptr_t addr) {
    for (auto it = g_blocks.begin(); it != g_blocks.end(); ++it)
        if (it->base == addr) {
            munmap(reinterpret_cast<void*>(it->base), it->len);
            g_blocks.erase(it);
            return true;
        }
    return false;
}

// only near blocks here, as the stand-in has no title image. every expected is checked before anything is written, and
// a block written to stays writable
uint32_t patchPaused(uintptr_t, const pengvin_code_patch_t* patches, size_t count, uint32_t) {
    for (size_t i = 0; i < count; i++) {
        const pengvin_code_patch_t& p = patches[i];
        if (p.len == 0 || p.len > PENGVIN_CODE_PATCH_MAX || !blockAt(p.addr, p.len)) return PENGVIN_CODE_INVALID;
        if (p.expected && memcmp(reinterpret_cast<const void*>(p.addr), p.expected, p.len) != 0) return PENGVIN_CODE_MISMATCH;
    }
    for (size_t i = 0; i < count; i++) {
        const pengvin_code_patch_t& p = patches[i];
        const Block* b = blockAt(p.addr, p.len);
        mprotect(reinterpret_cast<void*>(b->base), b->len, PROT_READ | PROT_WRITE | PROT_EXEC);
        memcpy(reinterpret_cast<void*>(p.addr), p.bytes, p.len);
    }
    return PENGVIN_CODE_OK;
}

bool regionQuery(uintptr_t, uintptr_t addr, pengvin_memory_region_t* out) {
    // all memory is plain read-write data here
    out->owner = PENGVIN_REGION_OWNER_HOST;
    out->base = addr & ~uintptr_t{0xFFF};
    out->allocation_base = out->base;
    out->region_size = 1u << 30;
    out->state = PENGVIN_MEM_COMMIT;
    out->protect = 0x04;
    out->kind = 0x20000;
    return true;
}

// ---- input --------------------------------------------------------------------------------------------------------

bool keyDown(uint8_t) { return false; }
bool focused() { return true; }
void blockTitle(uintptr_t, uint32_t) {}
pengvin_pad_vendor_t padVendor(uint32_t) { return PENGVIN_PAD_VENDOR_XBOX; }
void setPadKeys(uintptr_t, bool) {}
void blockKey(uintptr_t, uint8_t) {}
uint32_t scanCode(uintptr_t, uint8_t vk) { return vk; }
size_t keyText(uintptr_t, uint8_t vk, uint8_t, uint8_t* out, size_t cap) {
    if (!cap || vk < 'A' || vk > 'Z') return 0;
    out[0] = static_cast<uint8_t>(vk - 'A' + 'a');
    return 1;
}
uint32_t mouseButtons(uintptr_t) { return 0; }
size_t nativeCount(uintptr_t) { return 6789; }

// ---- the host's own -----------------------------------------------------------------------------------------------

void hostLog(uintptr_t, pengvin_log_level_t, pengvin_utf8_t msg) {
    g_log.emplace_back(reinterpret_cast<const char*>(msg.data), msg.len);
}

void hostToast(uintptr_t, pengvin_utf8_t msg, uint32_t) { g_toasts.emplace_back(reinterpret_cast<const char*>(msg.data), msg.len); }

pengvin_utf8_t view(const std::string& s) { return {reinterpret_cast<const uint8_t*>(s.data()), s.size()}; }

// ---- the overlay surface ------------------------------------------------------------------------------------------

Drawn g_drawn;
uint32_t g_nextCanvas = 1;

void sRect(uintptr_t, float, float, float, float, float, float, float, float, float) { g_drawn.rects++; }
void sOutline(uintptr_t, float, float, float, float, float, float, float, float, float, float) {}
void sLine(uintptr_t, float, float, float, float, float, float, float, float, float) { g_drawn.lines++; }
void sText(uintptr_t, float, float, pengvin_utf8_t, float, float, float, float, float, int32_t) {}
void sMeasure(uintptr_t, pengvin_utf8_t, float, float* w, float* h) { *w = *h = 0; }
int32_t sImage(uintptr_t, pengvin_utf8_t, float, float, float, float, float, float, float, float) { return 0; }
void sPushClip(uintptr_t, float, float, float, float) { g_drawn.clips++; }
void sPopClip(uintptr_t) {}
uint32_t sCanvasCreate(uintptr_t, uint32_t, uint32_t) { return g_drawn.canvasesMade++, g_nextCanvas++; }
int32_t sCanvasUpdate(uintptr_t, uint32_t, const uint8_t*, size_t, uint32_t) { return g_drawn.uploads++, 1; }
int32_t sCanvasDraw(uintptr_t, uint32_t, float, float, float, float, float, float, float, float) { return g_drawn.canvasDraws++, 1; }
void sCanvasDestroy(uintptr_t, uint32_t) {}
int32_t sCanvasUpdateRect(uintptr_t, uint32_t, uint32_t, uint32_t, uint32_t, uint32_t, const uint8_t*, size_t, uint32_t) {
    return g_drawn.uploads++, 1;
}
void sGradient(uintptr_t, float, float, float, float, const float (*)[4]) { g_drawn.gradients++; }
void sMesh(uintptr_t, uint32_t, const pengvin_mesh_vertex_t*, size_t vertices, const uint32_t*, size_t) {
    g_drawn.meshes++;
    g_drawn.meshVertices += static_cast<int>(vertices);
}

}  // namespace

const pengvin_host_api_t* host(const std::string& modDir) {
    g_modDir = modDir;
    g_dataDir = modDir + "/data";
    pengvin_host_api_t& a = g_api;
    a.abi_version = PENGVIN_MOD_ABI_VERSION;
    a.size = sizeof(pengvin_host_api_t);
    a.title_timestamp = 1794606036;
    a.mod_id = view(g_modId);
    a.data_dir = view(g_dataDir);
    a.mod_dir = view(g_modDir);
    a.log = hostLog;
    a.toast = hostToast;
    a.natives.exists = nativeExists;
    a.natives.invoke = nativeInvoke;
    a.natives.on_script_thread = onScriptThread;
    a.memory.read = memRead;
    a.memory.write = memWrite;
    a.memory.is_readable = memReadable;
    a.memory.title_tls_block = tlsBlock;
    a.memory_ext.run_guarded = runGuarded;
    a.code.near_alloc = nearAlloc;
    a.code.near_protect = nearProtect;
    a.code.near_free = nearFree;
    a.code.patch_paused = patchPaused;
    a.regions.query = regionQuery;
    a.fibers.spawn = fiberSpawn;
    a.fibers.cancel = fiberCancel;
    a.fibers.wait = fiberWait;
    a.input.is_key_down = keyDown;
    a.input.window_focused = focused;
    a.input.block_title = blockTitle;
    a.input.pad_vendor = padVendor;
    a.input_ext.set_pad_keys = setPadKeys;
    a.input_ext.block_key = blockKey;
    a.keyboard.scan_code = scanCode;
    a.keyboard.key_text = keyText;
    a.input_more.mouse_buttons = mouseButtons;
    a.natives_ext.count = nativeCount;
    return &g_api;
}

void tick(const pengvin_mod_callbacks_t& cb) {
    g_frame++;
    cb.tick(cb.user, static_cast<uint32_t>(g_frame), 1.0 / 60, true);
    for (size_t i = 0; i < g_fibers.size(); i++) {
        Fiber* f = g_fibers[i].get();
        if (f->done || f->wakeFrame > g_frame) continue;
        g_current = f;
        swapcontext(&g_scheduler, &f->ctx);
        g_current = nullptr;
    }
    std::erase_if(g_fibers, [](const auto& f) { return f->done; });
}

Drawn overlay(const pengvin_mod_callbacks_t& cb, float w, float h) {
    pengvin_overlay_t s{};
    s.size = sizeof(s);
    s.width = w;
    s.height = h;
    s.rect = sRect;
    s.outline = sOutline;
    s.line = sLine;
    s.text = sText;
    s.measure = sMeasure;
    s.image = sImage;
    s.push_clip = sPushClip;
    s.pop_clip = sPopClip;
    s.canvas_create = sCanvasCreate;
    s.canvas_update = sCanvasUpdate;
    s.canvas_draw = sCanvasDraw;
    s.canvas_destroy = sCanvasDestroy;
    s.canvas_update_rect = sCanvasUpdateRect;
    s.rect_gradient = sGradient;
    s.draw_mesh = sMesh;
    g_drawn = Drawn{};
    cb.overlay(cb.user, &s);
    return g_drawn;
}

const std::vector<std::string>& logged() { return g_log; }

const std::vector<std::string>& toasts() { return g_toasts; }

int fibersAlive() { return static_cast<int>(g_fibers.size()); }

}  // namespace fake
