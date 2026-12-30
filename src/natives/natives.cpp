// Natives by their 64-bit id (nativeInit, nativePush64, nativeCall), handed to PengVIn's natives.invoke, which finds
// the game's handler and calls it under its fault guard. The ids are the handlers' own, the same as ViceHook for
// Windows uses, so natives.h is shared.
#include "core/vicehook.h"
#include "host/host.h"

#include <atomic>
#include <cstring>
#include <memory>
#include <mutex>
#include <string>
#include <unordered_map>
#include <vector>

namespace {

// the call being built: the script thread's alone, as fibers switch only at a wait
uint64_t g_args[32];
uint64_t g_ret[16];
int g_argc;
uint64_t g_id;

// issue #9 upstream: a native that faults this many calls in a row is not called again this session
constexpr int kFaultCutoff = 3;
std::unordered_map<uint64_t, int> g_faultRun;

// the last call on this thread got an answer from the game: not missing, refused or faulted
thread_local bool t_answered;

bool invoke(uint64_t id, const uint64_t* args, int argc, uint64_t* ret) {
    t_answered = false;
    std::memset(ret, 0, sizeof(uint64_t) * 16);
    const auto& n = vh::host::api->natives;
    if (!n.exists(id)) {
        vhLogOnce("native " + std::to_string(id), "native 0x%016llX: not in this game build",
                  static_cast<unsigned long long>(id));
        return false;
    }
    int& run = g_faultRun[id];
    if (run >= kFaultCutoff) return false;
    if (n.invoke(id, args, static_cast<size_t>(argc), ret, 16)) {
        run = 0;
        t_answered = true;
        return true;
    }
    std::memset(ret, 0, sizeof(uint64_t) * 16);
    const std::string by = pluginName(callbackModule());
    vhLogOnce("native fault " + std::to_string(id) + " " + by, "native 0x%016llX: refused or faulted. %s called it",
              static_cast<unsigned long long>(id), by.empty() ? "A script" : by.c_str());
    if (++run == kFaultCutoff)
        vhLog("native 0x%016llX: faulted %d calls in a row: not called again this session", static_cast<unsigned long long>(id),
              kFaultCutoff);
    return false;
}

// nativeWatch: one watch of the host's for each watcher
struct Watch {
    uint64_t id;
    NativeWatcher fn;
    HMODULE module;
    uint64_t handle;
};
std::mutex g_watchLock;
std::vector<std::unique_ptr<Watch>> g_watches;

void onWatched(uintptr_t user, uint64_t hash, const uint64_t* args, uint32_t argc, const uint64_t* results) {
    auto* w = reinterpret_cast<Watch*>(user);
    struct Call {
        Watch* w;
        uint64_t hash;
        const uint64_t* args;
        uint32_t argc;
        const uint64_t* results;
    } c{w, hash, args, argc, results};
    if (!vh::host::guarded([](void* p) {
            auto* c = static_cast<Call*>(p);
            c->w->fn(c->hash, c->args, static_cast<int>(c->argc), c->results);
        }, &c))
        vhLogOnce("watch fault " + std::to_string(reinterpret_cast<uintptr_t>(w->fn)), "a native watcher of %s faulted",
                  pluginName(w->module).c_str());
}

}  // namespace

const uint64_t* nativeCallList(uint64_t id, const uint64_t* args, int argc) {
    thread_local uint64_t ret[16];
    std::memset(ret, 0, sizeof(ret));
    if (!vh::host::onScriptThread() || argc > 32) return ret;
    invoke(id, args, argc, ret);
    return ret;
}

bool nativeAnswered() { return t_answered; }

void nativeWatchDrop(HMODULE module) {
    std::vector<std::unique_ptr<Watch>> gone;
    {
        std::lock_guard<std::mutex> lock(g_watchLock);
        for (auto it = g_watches.begin(); it != g_watches.end();)
            if ((*it)->module == module) {
                gone.push_back(std::move(*it));
                it = g_watches.erase(it);
            } else {
                ++it;
            }
    }
    const auto& nw = vh::host::api->native_watch;
    for (auto& w : gone) nw.unwatch(nw.ctx, w->handle);
}

VH_API void nativeInit(uint64_t id) {
    if (!vh::host::onScriptThread()) return;
    g_id = id;
    g_argc = 0;
}

VH_API void nativePush64(uint64_t cell) {
    if (g_argc < 32 && vh::host::onScriptThread()) g_args[g_argc++] = cell;
}

VH_API uint64_t* nativeCall() {
    if (!vh::host::onScriptThread()) {
        thread_local uint64_t none[16];
        std::memset(none, 0, sizeof(none));
        static std::atomic<bool> said{false};
        if (!said.exchange(true)) vhLog("a native was called off the script thread (a worker thread?): refused");
        return none;
    }
    invoke(g_id, g_args, g_argc, g_ret);
    return g_ret;
}

VH_API BOOL nativeExists(uint64_t id) { return vh::host::api->natives.exists(id) ? TRUE : FALSE; }

VH_API int getNativeCount() {
    const auto& ext = vh::host::api->natives_ext;
    return static_cast<int>(ext.count(ext.ctx));
}

VH_API BOOL nativeWatch(uint64_t id, NativeWatcher watcher) {
    if (!watcher) return FALSE;
    auto w = std::make_unique<Watch>(Watch{id, watcher, moduleOf(reinterpret_cast<const void*>(watcher)), 0});
    pengvin_native_watch_desc_t d{};
    d.size = sizeof(d);
    d.hash = id;
    d.post = onWatched;
    d.user = reinterpret_cast<uintptr_t>(w.get());
    const auto& nw = vh::host::api->native_watch;
    w->handle = nw.watch(nw.ctx, &d);
    if (!w->handle) return FALSE;
    std::lock_guard<std::mutex> lock(g_watchLock);
    g_watches.push_back(std::move(w));
    return TRUE;
}
