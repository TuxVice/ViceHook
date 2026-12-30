// The game's memory and code for advanced plugins: memRead, memWrite, hookInstall, hookRemove, getGameBase and
// getGameImage. PengVIn answers what can be read or written (its regions table, as VirtualQuery would), and its detours
// table hooks the game's functions, chained with every other mod's. Linux only: faultGuard (PengVIn's fault guard, for
// __try), codeAlloc, codeProtect, codeFree and codeWrite (PengVIn's code table, for VirtualAlloc and VirtualProtect),
// memRegion (its regions table, for VirtualQuery) and getGameTls (the game's TLS block, for gs:[0x58]).
#include "core/vicehook.h"
#include "host/host.h"

#include <algorithm>
#include <cstring>
#include <mutex>
#include <vector>

namespace {

constexpr uint32_t kPageNoAccess = 0x01, kPageGuard = 0x100;
constexpr uint32_t kReadable = 0x02 | 0x04 | 0x08 | 0x20 | 0x40 | 0x80;
constexpr uint32_t kWritable = 0x04 | 0x08;  // data pages only: code is never written here
constexpr size_t kMost = 64u << 20;
constexpr uint32_t kPageReadWrite = 0x04, kPageExecuteRead = 0x20, kPageExecuteReadWrite = 0x40;
constexpr size_t kCodeWriteMost = 4096;  // a jump, a stub, a table of them: never more than a page at once
constexpr uint32_t kPatchAttempts = 50;

/** every page of [p, p+n) is committed, not a guard page, and has one of WANT's protections */
bool pagesAre(uintptr_t a, size_t n, uint32_t want) {
    if (a < 0x10000 || n == 0 || n > kMost || a + n < a) return false;
    const auto& r = vh::host::api->regions;
    for (const uintptr_t end = a + n; a < end;) {
        pengvin_memory_region_t mi{};
        mi.size = sizeof(mi);
        if (!r.query(r.ctx, a, &mi) || mi.state != PENGVIN_MEM_COMMIT || (mi.protect & (kPageGuard | kPageNoAccess)) ||
            !(mi.protect & want) || !mi.region_size)
            return false;
        a = mi.base + mi.region_size;
    }
    return true;
}

struct Hook {
    int id;
    HMODULE module;
    uintptr_t target;
    uint64_t handle;
};
std::mutex g_lock;
std::vector<Hook> g_hooks;
int g_nextId = 1;

const char* hookError(uint32_t e) {
    switch (e) {
        case PENGVIN_HOOK_INVALID: return "not a function of the game's, or the detour isn't code";
        case PENGVIN_HOOK_BYTES_DIFFER: return "its bytes are not the ones expected";
        case PENGVIN_HOOK_UNSUPPORTED: return "its first instructions can't be moved";
        case PENGVIN_HOOK_NO_MEMORY: return "no memory within reach of it";
        case PENGVIN_HOOK_BUSY: return "the jump couldn't be written now";
        case PENGVIN_HOOK_TAKEN: return "it is already hooked in a way that can't be chained";
        default: return "refused";
    }
}

}  // namespace

void hooksDrop(HMODULE module) {
    std::vector<Hook> gone;
    {
        std::lock_guard<std::mutex> lock(g_lock);
        for (auto it = g_hooks.begin(); it != g_hooks.end();)
            if (it->module == module) {
                gone.push_back(*it);
                it = g_hooks.erase(it);
            } else {
                ++it;
            }
    }
    const auto& d = vh::host::api->detours;
    for (const Hook& h : gone) d.remove(d.ctx, h.handle);
}

VH_API BOOL memRead(const void* address, void* out, size_t size) {
    const auto a = reinterpret_cast<uintptr_t>(address);
    if (!out || !pagesAre(a, size, kReadable)) return FALSE;
    return vh::host::read(a, out, size) ? TRUE : FALSE;
}

VH_API BOOL memWrite(void* address, const void* in, size_t size) {
    const auto a = reinterpret_cast<uintptr_t>(address);
    if (!in || !pagesAre(a, size, kWritable)) return FALSE;
    return vh::host::write(a, in, size) ? TRUE : FALSE;
}

VH_API int hookInstall(HMODULE module, void* target, void* detour, void** original, const void* expected, int expectedSize) {
    const std::string who = pluginName(module).empty() ? "a plugin" : pluginName(module);
    if (!target || !detour || expectedSize < 0 || expectedSize > 64 || (expectedSize && !expected)) {
        vhLog("hookInstall: %s: a bad argument", who.c_str());
        return 0;
    }
    if (original) *original = nullptr;
    // PengVIn checks 5 to 32 bytes: more are compared here, and fewer than 5 are compared here too
    size_t hostLen = static_cast<size_t>(expectedSize);
    if (expectedSize) {
        std::vector<uint8_t> now(static_cast<size_t>(expectedSize));
        if (!vh::host::read(reinterpret_cast<uintptr_t>(target), now.data(), now.size()) ||
            std::memcmp(now.data(), expected, now.size()) != 0) {
            vhLog("hookInstall: %s: the bytes at %p are not the ones expected (another game build?)", who.c_str(), target);
            return 0;
        }
        hostLen = std::clamp<size_t>(hostLen, 5, 32);
        if (static_cast<size_t>(expectedSize) < 5) hostLen = 0;
    }
    {
        std::lock_guard<std::mutex> lock(g_lock);
        for (const Hook& h : g_hooks)
            if (h.target == reinterpret_cast<uintptr_t>(target)) {
                vhLog("hookInstall: %s: %p is already hooked through ViceHook", who.c_str(), target);
                return 0;
            }
    }
    alignas(8) static thread_local uintptr_t orig;
    orig = 0;
    pengvin_detour_desc_t d{};
    d.size = sizeof(d);
    d.target = reinterpret_cast<uintptr_t>(target);
    d.expected = hostLen ? static_cast<const uint8_t*>(expected) : nullptr;
    d.expected_len = hostLen;
    d.detour = reinterpret_cast<uintptr_t>(detour);
    d.out_original = original ? reinterpret_cast<uintptr_t*>(original) : &orig;
    uint64_t handle = 0;
    const auto& api = vh::host::api->detours;
    const uint32_t e = api.install(api.ctx, &d, &handle);
    if (e != PENGVIN_HOOK_OK) {
        vhLog("hookInstall: %s: %p: %s", who.c_str(), target, hookError(e));
        return 0;
    }
    std::lock_guard<std::mutex> lock(g_lock);
    const int id = g_nextId++;
    g_hooks.push_back({id, module, reinterpret_cast<uintptr_t>(target), handle});
    vhLog("hookInstall: %s hooked game+0x%llX", who.c_str(),
          static_cast<unsigned long long>(reinterpret_cast<uintptr_t>(target) - vh::host::gameBase()));
    return id;
}

VH_API BOOL hookRemove(int id) {
    Hook h{};
    {
        std::lock_guard<std::mutex> lock(g_lock);
        const auto it = std::find_if(g_hooks.begin(), g_hooks.end(), [&](const Hook& x) { return x.id == id; });
        if (it == g_hooks.end()) return FALSE;
        h = *it;
        g_hooks.erase(it);
    }
    const auto& d = vh::host::api->detours;
    return d.remove(d.ctx, h.handle) == PENGVIN_HOOK_OK ? TRUE : FALSE;
}

VH_API BOOL faultGuard(void (*fn)(void*), void* arg, int* signal) {
    if (signal) *signal = 0;
    if (!fn) return FALSE;
    uint32_t sig = 0;
    const bool ok = vh::host::guarded(fn, arg, &sig);
    if (signal) *signal = static_cast<int>(sig);
    return ok ? TRUE : FALSE;
}

VH_API void* codeAlloc(size_t size, BOOL executable) {
    if (size == 0 || size > kMost) return nullptr;
    const auto& c = vh::host::api->code;
    const uintptr_t p = c.near_alloc(c.ctx, size, executable ? kPageExecuteReadWrite : kPageReadWrite);
    if (!p) vhLog("codeAlloc: no memory within reach of the game for %zu bytes", size);
    return reinterpret_cast<void*>(p);
}

VH_API BOOL codeProtect(void* address, size_t size, DWORD access) {
    if (!address || size == 0 ||
        (access != kPageReadWrite && access != kPageExecuteRead && access != kPageExecuteReadWrite))
        return FALSE;
    const auto& c = vh::host::api->code;
    return c.near_protect(c.ctx, reinterpret_cast<uintptr_t>(address), size, access) ? TRUE : FALSE;
}

VH_API BOOL codeFree(void* address) {
    if (!address) return FALSE;
    const auto& c = vh::host::api->code;
    return c.near_free(c.ctx, reinterpret_cast<uintptr_t>(address)) ? TRUE : FALSE;
}

VH_API BOOL codeWrite(void* address, const void* bytes, size_t size, const void* expected) {
    if (!address || !bytes || size == 0 || size > kCodeWriteMost) return FALSE;
    // the host takes 64 bytes a patch: one call writes them all, with the game's threads stopped once
    std::vector<pengvin_code_patch_t> patches;
    for (size_t at = 0; at < size; at += PENGVIN_CODE_PATCH_MAX) {
        pengvin_code_patch_t p{};
        p.size = sizeof(p);
        p.len = static_cast<uint32_t>(std::min<size_t>(PENGVIN_CODE_PATCH_MAX, size - at));
        p.addr = reinterpret_cast<uintptr_t>(address) + at;
        p.expected = expected ? static_cast<const uint8_t*>(expected) + at : nullptr;
        p.bytes = static_cast<const uint8_t*>(bytes) + at;
        patches.push_back(p);
    }
    const auto& c = vh::host::api->code;
    const uint32_t e = c.patch_paused(c.ctx, patches.data(), patches.size(), kPatchAttempts);
    if (e == PENGVIN_CODE_OK) return TRUE;
    vhLog("codeWrite: %zu bytes at %p: %s", size, address,
          e == PENGVIN_CODE_MISMATCH ? "the bytes there are not the ones expected"
          : e == PENGVIN_CODE_BUSY   ? "the game's threads didn't stop in time"
          : e == PENGVIN_CODE_FAILED ? "the protection change was refused"
                                     : "not in the game's image or a codeAlloc block");
    return FALSE;
}

VH_API BOOL memRegion(const void* address, VhRegion* out) {
    if (!out) return FALSE;
    const auto& r = vh::host::api->regions;
    pengvin_memory_region_t mi{};
    mi.size = sizeof(mi);
    if (!r.query(r.ctx, reinterpret_cast<uintptr_t>(address), &mi)) return FALSE;
    *out = VhRegion{};
    out->base = reinterpret_cast<void*>(mi.base);
    out->allocationBase = reinterpret_cast<void*>(mi.allocation_base);
    out->allocationProtect = mi.allocation_protect;
    out->regionSize = static_cast<size_t>(mi.region_size);
    out->state = mi.state;
    out->protect = mi.protect;
    out->type = mi.kind;
    return TRUE;
}

VH_API void* getGameTls() { return reinterpret_cast<void*>(vh::host::tlsBlock()); }

VH_API void* getGameBase() { return reinterpret_cast<void*>(vh::host::gameBase()); }

VH_API void* getGameImage(size_t* size) {
    if (size) *size = vh::host::gameBase() ? vh::host::gameSize() : 0;
    return reinterpret_cast<void*>(vh::host::gameBase());
}
