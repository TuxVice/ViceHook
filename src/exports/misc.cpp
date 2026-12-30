// ViceHook about itself: its version and build, which exports work here (getHookFeature), its log, and the layer.
#include "core/log.h"
#include "core/strings.h"
#include "core/vicehook.h"
#include "exports/unsupported.h"
#include "game/engine.h"
#include "host/host.h"
#include "version.h"

#include <dlfcn.h>

#include <atomic>
#include <cstdio>
#include <cstring>
#include <string>

namespace {

constexpr uint32_t kHookVersion = (VH_VERSION_MAJOR << 16) | (VH_VERSION_MINOR << 8) | VH_VERSION_PATCH;

std::atomic<bool> g_perfLog{false};

/** this library's own handle, for its exports by name */
void* self() {
    static void* handle = [] {
        Dl_info info{};
        return dladdr(reinterpret_cast<void*>(&getHookVersion), &info) && info.dli_fname
                   ? dlopen(info.dli_fname, RTLD_NOW | RTLD_NOLOAD)
                   : nullptr;
    }();
    return handle;
}

bool found(std::initializer_list<EnginePattern> ps) { return patternNeed(ps).empty(); }

}  // namespace

VH_API uint32_t getHookVersion() { return kHookVersion; }

VH_API int getHookBuild(char* out, int cap) {
    char b[128];
    snprintf(b, sizeof(b), "%s linux.%d %s %s", VH_VERSION_TEXT, VH_PORT, VH_RELEASE ? "release" : "dev", VH_COMMIT);
    return vh::copyUtf8(out, cap, b);
}

VH_API int getHookFeature(const char* name) {
    if (!name || !*name || !dlsym(self(), name)) return -1;
    if (exportUnsupported(name)) return 0;
    static const char* const kSpawn[] = {"spawnObject", "spawnVehicle", "spawnPed", "giveWeapon"};
    for (const char* s : kSpawn)
        if (!strcmp(name, s)) return knownBuild() && found({P_PIN, P_UNPIN});
    if (!strcmp(name, "worldGetAll") || !strcmp(name, "worldGetNear"))
        return found({P_PED_POOL, P_VEHICLE_POOL, P_OBJECT_POOL, P_ENTITY_HANDLE});
    if (!strcmp(name, "poolCapacity")) return found({P_PED_POOL, P_VEHICLE_POOL, P_OBJECT_POOL});
    if (!strncmp(name, "scriptSpawnCount", 16)) return found({P_PED_POOL, P_VEHICLE_POOL, P_OBJECT_POOL, P_ENTITY_HANDLE});
    if (!strcmp(name, "raycast")) return nativeExists(0x5CE1AA79C886F927ull) && nativeExists(0xAEF704E212175383ull);
    if (!strcmp(name, "worldToScreen")) return nativeExists(0x3374F13934AF2850ull);
    return 1;
}

VH_API void logLine(const char* utf8) {
    if (utf8) vhLog("%s", utf8);
}

VH_API int getLogPath(char* out, int cap) { return vh::copyUtf8(out, cap, vh::log::logPath()); }

VH_API int getLayerName(char* out, int cap) {
    return vh::copyUtf8(out, cap, "PengVIn (native Linux; ViceHook for Linux " VH_VERSION_TEXT ")");
}

VH_API void setPerfLog(BOOL on) {
    if (g_perfLog.exchange(on != FALSE) == (on != FALSE)) return;
    vhLog(on ? "perf: on (a plugin asked): each plugin's time per frame, every 10 s" : "perf: off (a plugin asked)");
}

/** every 10 s while perf logging is on: each plugin's time per frame */
void perfTick() {
    static uint64_t last;
    if (!g_perfLog || nowMs() - last < 10000) return;
    last = nowMs();
    for (int i = 0; i < getPluginCount(); i++) {
        char name[256];
        float most = 0;
        const float avg = getPluginTime(i, &most);
        if (avg >= 0 && getPluginInfo(i, name, sizeof(name), nullptr) >= 0)
            vhLog("perf: %s %.2f ms a frame, %.2f at most", name, avg, most);
    }
}
