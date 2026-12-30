// Plugin scripts (scriptRegister, scriptWait; docs/PLUGINS.md "Scripts"). Each script's main function runs in a fiber
// of PengVIn's (host fibers table): resumed on the game's script thread once a tick, on its own 1 MiB stack, so it may
// call natives and loop with WAIT. A script that ends or is unregistered is parked at its next wait and its fiber is
// cancelled at the next tick, never from inside itself.
#include "core/vicehook.h"
#include "host/host.h"

#include <algorithm>
#include <atomic>
#include <memory>
#include <mutex>
#include <vector>

namespace {

struct Script {
    HMODULE module;
    void (*main)();
    uint64_t fiber = 0;       // the host's handle, 0 for a stand-in (asScriptOf) or one not started yet
    std::atomic<bool> dead{false};
    bool ended = false;       // its main function returned: the host ended the fiber itself
    double resumedAt = 0;     // when its fiber last got the thread, for the plugin's time
};

struct Unload {
    HMODULE module;
    void (*fn)();
};

std::mutex g_lock;  // g_pending, g_scripts' membership, g_unload
std::vector<std::unique_ptr<Script>> g_pending, g_scripts;
std::vector<Unload> g_unload;
Script* g_current;  // the script thread's: whose code runs now

const pengvin_fibers_api_t& fibers() { return vh::host::api->fibers; }

/** the fiber's entry: the script's main function, which returns only when the script is done */
void fiberEntry(uintptr_t user) {
    auto* s = reinterpret_cast<Script*>(user);
    g_current = s;
    s->resumedAt = perfMs();
    s->main();
    pluginTime(s->module, perfMs() - s->resumedAt);
    vhLog("a script of %s returned: it ended", pluginName(s->module).c_str());
    s->ended = true;
    s->dead = true;
    g_current = nullptr;
}

/** cancel the fibers of scripts that are dead, and forget them; script thread */
void purgeDead() {
    std::vector<std::unique_ptr<Script>> gone;
    {
        std::lock_guard<std::mutex> lock(g_lock);
        auto it = std::stable_partition(g_scripts.begin(), g_scripts.end(), [](const auto& s) { return !s->dead; });
        std::move(it, g_scripts.end(), std::back_inserter(gone));
        g_scripts.erase(it, g_scripts.end());
    }
    for (auto& s : gone)
        if (s->fiber && !s->ended) fibers().cancel(fibers().ctx, s->fiber);
}

}  // namespace

void scriptsTick() {
    g_current = nullptr;
    purgeDead();
    std::vector<std::unique_ptr<Script>> fresh;
    {
        std::lock_guard<std::mutex> lock(g_lock);
        fresh.swap(g_pending);
    }
    for (auto& s : fresh) {
        s->fiber = fibers().spawn(fibers().ctx, fiberEntry, reinterpret_cast<uintptr_t>(s.get()));
        if (!s->fiber) {
            vhLog("a script of %s couldn't start: PengVIn refused its fiber", pluginName(s->module).c_str());
            continue;
        }
        std::lock_guard<std::mutex> lock(g_lock);
        g_scripts.push_back(std::move(s));
    }
}

HMODULE callbackModule() { return vh::host::onScriptThread() && g_current ? g_current->module : nullptr; }

bool scriptCanWait() { return g_current && g_current->fiber && vh::host::onScriptThread(); }

bool asScriptOf(HMODULE module, void (*fn)(void*), void* arg) {
    Script standIn;
    standIn.module = module;
    standIn.main = nullptr;
    Script* const was = g_current;
    g_current = &standIn;
    const double t0 = perfMs();
    const bool ok = vh::host::guarded(fn, arg);
    if (module) pluginTime(module, perfMs() - t0);
    g_current = was;
    return ok;
}

void scriptWaitHeld() { scriptWait(0); }

void scriptsDrop(HMODULE module) {
    std::vector<Unload> handlers;
    {
        std::lock_guard<std::mutex> lock(g_lock);
        for (auto it = g_unload.begin(); it != g_unload.end();)
            if (it->module == module) {
                handlers.push_back(*it);
                it = g_unload.erase(it);
            } else {
                ++it;
            }
    }
    for (const Unload& h : handlers)
        if (!asScriptOf(module, [](void* p) { reinterpret_cast<void (*)()>(p)(); }, reinterpret_cast<void*>(h.fn)))
            vhLog("an unload handler of %s faulted", pluginName(module).c_str());
    scriptUnregister(module);
    purgeDead();
}

void scriptsStop() {
    {
        std::lock_guard<std::mutex> lock(g_lock);
        for (auto& s : g_scripts) s->dead = true;
        g_pending.clear();
    }
    purgeDead();
}

VH_API void scriptRegister(HMODULE module, void (*main)()) {
    if (!main) return;  // its fiber would run address 0
    std::lock_guard<std::mutex> lock(g_lock);
    auto s = std::make_unique<Script>();
    s->module = module;
    s->main = main;
    g_pending.push_back(std::move(s));
    vhLog("script registered by module %p", module);
}

// Script Hook V's name for a module's second (third, ...) script: scriptRegister already gives each its own fiber, and
// scriptUnregister ends them all.
VH_API void scriptRegisterAdditionalThread(HMODULE module, void (*main)()) { scriptRegister(module, main); }

VH_API void scriptUnregister(HMODULE module) {
    std::lock_guard<std::mutex> lock(g_lock);
    for (auto& s : g_scripts)
        if (s->module == module) s->dead = true;
    std::erase_if(g_pending, [&](const auto& s) { return s->module == module; });
}

VH_API void unloadHandlerRegister(HMODULE module, void (*handler)()) {
    if (!handler) return;
    std::lock_guard<std::mutex> lock(g_lock);
    g_unload.push_back({module, handler});
}

VH_API void scriptWait(DWORD ms) {
    Script* const s = g_current;
    if (!s || !s->fiber || !vh::host::onScriptThread()) return;  // not inside a script fiber (a handler, a callback)
    overlayLayerStop();
    pluginTime(s->module, perfMs() - s->resumedAt);
    fibers().wait(fibers().ctx, static_cast<double>(ms));
    g_current = s;
    s->resumedAt = perfMs();
    // unregistered while it waited: it stays parked here until the tick cancels its fiber
    while (s->dead) fibers().wait(fibers().ctx, 1e9);
}
