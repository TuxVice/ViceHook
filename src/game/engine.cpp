// The engine patterns, searched once in the game image's code at the first tick, when PengVIn has the game mapped and
// patched. A pattern must match exactly once: one that doesn't leaves its result empty, the log says why, and the
// features that need it turn themselves off. Every pattern was taken from build 1.0.2.1 by upstream ViceHook.
#include "game/engine.h"

#include "core/strings.h"
#include "core/vicehook.h"
#include "game/patterns.h"
#include "host/host.h"

#include <cstring>
#include <string>
#include <vector>

namespace {

// the time update's code that keeps two of the game's three pause bytes (paused_script at +31, paused_screen at +8)
constexpr char kPauseBytes[] = "8A 05 ? ? ? ? 38 05 ? ? ? ? 74 06 88 05 ? ? ? ? 80 3D ? ? ? ? 01 75 0E C6 05 ? ? ? ? 01 C6 05 ? ? ? ? 00";

struct Pattern {
    const char* name;
    const char* bytes;
    int disp;          // -1: the match is the result (a function), else where the rip-relative disp32 at match + disp points
    const char* uses;  // the features that turn off without it
    int tail = 0;      // bytes of the same instruction after its disp32
};

// indexed by EnginePattern
constexpr Pattern kPatterns[P_COUNT] = {
    // pin: the engine's strong-handle helper void(holder, object), keeps a task object alive
    {"pin", "41 57 41 56 41 54 56 57 53 48 83 EC 38 48 89 D7 8B 05 ? ? ? ?", -1, "spawning"},
    // unpin: releases that handle, void(holder)
    {"unpin", "41 57 41 56 41 54 56 57 53 48 83 EC 28 83 39 00 48 89 CE", -1, "spawning"},
    // ped_pool: the global pointing at the ped pool's header, read by what _GET_NUM_FREE_SLOTS_IN_PED_POOL counts
    {"ped_pool", "48 83 EC 28 E8 ? ? ? ? 48 8B 0D ? ? ? ? 2B 41 10 89 C1 C1 F9 1F", 12, "worldGetAll, worldGetNear"},
    // vehicle_pool: a slot lookup in the vehicle pool
    {"vehicle_pool", "48 8B 0D ? ? ? ? 4C 89 C7 89 D0 25 FF FF 01 00 4C 8B 41 28 45 8B", 3, "worldGetAll, worldGetNear"},
    // object_pool: the same lookup in the object pool
    {"object_pool", "48 8B 05 ? ? ? ? 48 8B 4C 24 20 81 E1 FF FF 01 00 48 8B 50 28 8B", 3, "worldGetAll, worldGetNear"},
    // entity_handle: the script handle of an entity, void(entity, out16, mode); mode 0 only looks it up
    {"entity_handle",
     "41 56 56 57 53 48 83 EC 38 C5 F8 57 C0 48 89 D6 48 89 CF C5 F8 29 44 24 20 41 83 F8 02 74 20 41 83 F8 01 75 1E", -1,
     "worldGetAll, worldGetNear"},
    // ui_app_open: is one of the game's own screens open, bool(u32 name hash); the game's thread only
    {"ui_app_open",
     "56 48 83 EC 20 89 CE E8 ? ? ? ? 48 85 C0 74 15 0F B7 50 28 48 8B 48 20 41 89 F0 48 83 C4 20 5E E9 ? ? ? ? 31 C0 48 83 C4 20 5E C3 CC CC E9",
     -1, "gameState's map and pause menu"},
    {"paused_script", kPauseBytes, 31, "gameState's paused", 1},
    {"paused_screen", kPauseBytes, 8, "gameState's paused"},
    {"pause_request", "08 0D ? ? ? ? C3 CC CC CC CC CC CC CC CC CC F6 D1 20 0D ? ? ? ? C3", 2, "gameState's paused"},
    // loading_screen: the dword that is not 0 while a loading screen is up
    {"loading_screen", "56 48 83 EC 20 8B 05 ? ? ? ? 39 C8 75 06 48 83 C4 20 5E C3 89 CE 89 C1 89 F2 E8 ? ? ? ? 89 35 ? ? ? ? EB E7", 7,
     "gameState's loading on a thread of your own"},
};

// the game builds ViceHook knows, by PE timestamp: the task and pool layouts spawning reads were checked on these
constexpr BuildInfo kBuilds[] = {
    {1794606036, "Xbox Series 1.0.2.1"},
};

struct Found {
    uintptr_t at = 0;
    int matches = 0;
};
Found g_found[P_COUNT];
bool g_resolved;

/** the image's code: each section the headers call executable and PengVIn says can be read */
std::vector<std::pair<const uint8_t*, size_t>> codeRanges() {
    std::vector<std::pair<const uint8_t*, size_t>> out;
    const uintptr_t base = vh::host::gameBase();
    uint8_t headers[4096];
    if (!base || !vh::host::read(base, headers, sizeof(headers))) return out;
    for (const auto& s : vh::patterns::peSections(headers, sizeof(headers))) {
        if (!s.code || !s.size || s.rva + static_cast<uint64_t>(s.size) > vh::host::gameSize()) continue;
        const uintptr_t lo = base + s.rva;
        if (!vh::host::api->memory.is_readable(lo, s.size)) {
            vhLog("patterns: section %s is not readable, not searched", s.name);
            continue;
        }
        out.emplace_back(reinterpret_cast<const uint8_t*>(lo), s.size);
    }
    return out;
}

/** every match in the image's code, at most MAX */
std::vector<uintptr_t> matches(const vh::patterns::Pattern& pat, size_t max) {
    std::vector<uintptr_t> out;
    for (const auto& [lo, size] : codeRanges()) {
        for (size_t off : vh::patterns::find(lo, size, pat, max - out.size()))
            out.push_back(reinterpret_cast<uintptr_t>(lo) + off);
        if (out.size() >= max) break;
    }
    return out;
}

}  // namespace

void engineStart() {
    if (g_resolved) return;
    g_resolved = true;
    const uintptr_t base = vh::host::gameBase(), end = base + vh::host::gameSize();
    const char* lastBytes = nullptr;  // patterns that share their bytes sit side by side and are searched once
    std::vector<uintptr_t> m;
    for (int i = 0; i < P_COUNT; i++) {
        const Pattern& p = kPatterns[i];
        Found& r = g_found[i];
        if (p.bytes != lastBytes) {
            const auto pat = vh::patterns::parse(p.bytes);
            m = pat ? matches(*pat, 16) : std::vector<uintptr_t>{};
            lastBytes = p.bytes;
        }
        r.matches = static_cast<int>(m.size());
        if (m.size() == 1) {
            uintptr_t at = m[0];
            if (p.disp >= 0) {
                int32_t d = 0;
                std::memcpy(&d, reinterpret_cast<const void*>(at + p.disp), 4);
                at = vh::patterns::ripTarget(at, d, p.disp, p.tail);
            }
            if (at >= base && at < end) r.at = at;
        }
        if (r.at)
            vhLog("pattern %s: game+0x%llX", p.name, static_cast<unsigned long long>(r.at - base));
        else
            vhLog("pattern %s: %s; off: %s", p.name,
                  r.matches == 1 ? "its target is outside the game image"
                  : r.matches    ? (std::to_string(r.matches) + (r.matches == 16 ? "+" : "") + " matches, not one").c_str()
                                 : "not found",
                  p.uses);
    }
    const BuildInfo* b = knownBuild();
    vhLog("game build: PE timestamp %u (%s)", vh::host::api->title_timestamp, b ? b->name : "not one ViceHook knows");
}

uintptr_t pattern(EnginePattern p) { return g_found[p].at; }

std::string patternNeed(std::initializer_list<EnginePattern> need) {
    std::string missing;
    for (EnginePattern p : need)
        if (!g_found[p].at) missing += std::string(missing.empty() ? "" : ", ") + kPatterns[p].name;
    return missing.empty() ? "" : "off: engine pattern " + missing + " not found in this game (see ViceHook.log)";
}

const BuildInfo* knownBuild() {
    for (const BuildInfo& b : kBuilds)
        if (b.timestamp == vh::host::api->title_timestamp) return &b;
    return nullptr;
}

VH_API void* patternFind(const char* text, int* count) {
    if (count) *count = 0;
    if (!text || !vh::host::gameBase()) return nullptr;
    size_t fixed = 0;
    const auto pat = vh::patterns::parse(text, &fixed);
    if (!pat || fixed < 4 || pat->size() > 256) return nullptr;  // at least 4 fixed bytes, at most 256 in all
    const std::vector<uintptr_t> m = matches(*pat, 16);
    if (count) *count = static_cast<int>(m.size());
    return m.empty() ? nullptr : reinterpret_cast<void*>(m.front());
}

VH_API int getPatterns(char* out, int cap) {
    int n = 0;
    std::string missing;
    for (int i = 0; i < P_COUNT; i++)
        if (g_found[i].at)
            n++;
        else
            missing += std::string(missing.empty() ? "" : ", ") + kPatterns[i].name;
    std::string s = std::to_string(n) + " of " + std::to_string(P_COUNT) + " engine patterns resolved";
    if (!missing.empty()) s += "; not found: " + missing;
    return vh::copyUtf8(out, cap, s);
}

VH_API uint32_t getGameVersion() { return vh::host::api->title_timestamp; }

VH_API int getGameBuildName(char* out, int cap) {
    const BuildInfo* b = knownBuild();
    return vh::copyUtf8(out, cap, b ? b->name : "");
}

VH_API bool gameStoryKnown() { return false; }
