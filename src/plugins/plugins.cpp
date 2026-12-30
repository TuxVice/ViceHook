// Plugins: the .so files in plugins/ beside libViceHook.so (docs/PLUGINS.md). Each loads from a copy in the data folder,
// so the file in plugins/ can be rebuilt while the game runs and a reload always maps the new code. A plugin links
// against libViceHook.so: the dynamic loader finds this copy, which PengVIn has loaded, by its soname.
//
// A plugin's HMODULE is its load address. Unloading one ends its scripts, runs its unload handlers and takes away
// everything it registered before its library goes.
#include "core/config.h"
#include "core/paths.h"
#include "core/strings.h"
#include "core/vicehook.h"
#include "host/host.h"

#include <dlfcn.h>
#include <link.h>

#include <algorithm>
#include <atomic>
#include <cmath>
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <mutex>
#include <string_view>
#include <vector>

namespace fs = std::filesystem;

namespace {

// the error a plugin that didn't load has, as LoadLibrary's on Windows
constexpr uint32_t kErrorNotFound = 126;    // ERROR_MOD_NOT_FOUND: dlopen failed
constexpr uint32_t kErrorBadFormat = 193;   // ERROR_BAD_EXE_FORMAT: not a Linux x86-64 library

struct Plugin {
    std::string file;  // its name in plugins/
    std::string copy;  // the copy it runs from
    void* handle = nullptr;
    HMODULE module = nullptr;
    uint32_t error = 0;
    std::string needs;  // why it isn't loaded, for getPluginNeeds
    int faults = 0;
    double frameMs = 0;      // this frame's time so far
    double averageMs = 0;    // over about a second
    double mostMs = 0;       // the most in one frame lately
    uint64_t mostAt = 0;
    bool slowSaid = false;
};

std::mutex g_lock;
std::vector<Plugin> g_plugins;
std::atomic<bool> g_reload{false};
std::vector<HMODULE> g_switchOff;  // faulted three times: unloaded at the end of the tick
unsigned g_generation;

bool isElf(const std::string& path, bool* pe) {
    char head[4] = {};
    std::ifstream in(path, std::ios::binary);
    in.read(head, 4);
    *pe = head[0] == 'M' && head[1] == 'Z';
    return in.gcount() == 4 && head[0] == 0x7F && head[1] == 'E' && head[2] == 'L' && head[3] == 'F';
}

HMODULE baseOf(void* handle) {
    link_map* lm = nullptr;
    if (dlinfo(handle, RTLD_DI_LINKMAP, &lm) != 0 || !lm) return nullptr;
    Dl_info info{};
    return dladdr(reinterpret_cast<void*>(lm->l_ld), &info) ? info.dli_fbase : reinterpret_cast<HMODULE>(lm->l_addr);
}

/** whether the player switched a plugin off: ViceHook.ini [plugins] off, file names with or without .so */
bool switchedOff(const std::string& file) {
    const auto list = vh::config::get(vh::config::hookIni(), "plugins", "off");
    if (!list) return false;
    const std::string name = vh::lower(file), stem = name.substr(0, name.rfind('.'));
    for (size_t at = 0; at <= list->size();) {
        size_t comma = list->find(',', at);
        if (comma == std::string::npos) comma = list->size();
        const std::string item = vh::lower(vh::trim(std::string_view(*list).substr(at, comma - at)));
        if (!item.empty() && (item == name || item == stem)) return true;
        at = comma + 1;
    }
    return false;
}

/** load one plugin; its record says how it went */
void load(Plugin& p) {
    if (switchedOff(p.file)) {
        p.error = VH_PLUGIN_OFF;
        p.needs = "it is switched off in ViceHook.ini ([plugins] off): take it out of that list and press the reload key to load it";
        vhLog("plugin %s: off (ViceHook.ini [plugins] off)", p.file.c_str());
        return;
    }
    const std::string path = vh::paths::plugins() + "/" + p.file;
    bool pe = false;
    if (!isElf(path, &pe)) {
        p.error = kErrorBadFormat;
        p.needs = pe ? "it is a Windows plugin (.asi or .dll): it needs a Linux build of it (a .so made with ViceHook's Linux SDK)"
                     : "it is not a Linux library";
        vhLog("plugin %s: not loaded: %s", p.file.c_str(), p.needs.c_str());
        return;
    }
    const std::string copies = vh::paths::data() + "/copies";
    std::error_code e;
    fs::create_directories(copies, e);
    const std::string stem = p.file.substr(0, p.file.rfind('.'));
    p.copy = copies + "/" + stem + "~" + std::to_string(++g_generation) + ".so";
    fs::copy_file(path, p.copy, fs::copy_options::overwrite_existing, e);
    if (e) {
        p.error = kErrorNotFound;
        p.needs = "it couldn't be copied to " + copies + " (" + e.message() + ")";
        vhLog("plugin %s: not loaded: %s", p.file.c_str(), p.needs.c_str());
        return;
    }
    p.handle = dlopen(p.copy.c_str(), RTLD_NOW | RTLD_LOCAL);
    if (!p.handle) {
        const char* why = dlerror();
        p.error = kErrorNotFound;
        p.needs = std::string("it didn't load: ") + (why ? why : "no reason given");
        vhLog("plugin %s: %s", p.file.c_str(), p.needs.c_str());
        fs::remove(p.copy, e);
        return;
    }
    p.module = baseOf(p.handle);
    p.error = 0;
    vhLog("plugin %s loaded at %p", p.file.c_str(), p.module);
    if (auto onLoad = reinterpret_cast<void (*)()>(dlsym(p.handle, "ViceHookOnLoad"))) {
        if (!vh::host::guarded([](void* f) { reinterpret_cast<void (*)()>(f)(); }, reinterpret_cast<void*>(onLoad)))
            vhLog("plugin %s: its ViceHookOnLoad faulted", p.file.c_str());
    }
}

/** take everything a plugin registered away, then its library */
void unload(Plugin& p) {
    if (!p.handle) return;
    const HMODULE m = p.module;
    scriptsDrop(m);
    eventsDrop(m);
    menuDrop(m);
    hooksDrop(m);
    inputDrop(m);
    claimsDrop(m);
    overlayDrop(m);
    nativeWatchDrop(m);
    dlclose(p.handle);
    p.handle = nullptr;
    p.module = nullptr;
    std::error_code e;
    fs::remove(p.copy, e);
    vhLog("plugin %s unloaded", p.file.c_str());
}

/** the plugin files in plugins/, in name order */
std::vector<std::string> pluginFiles() {
    std::vector<std::string> out;
    std::error_code e;
    fs::create_directories(vh::paths::plugins(), e);
    for (const auto& entry : fs::directory_iterator(vh::paths::plugins(), e)) {
        const std::string name = entry.path().filename().string();
        const std::string ext = vh::lower(entry.path().extension().string());
        if (name.empty() || name[0] == '.' || !entry.is_regular_file()) continue;
        if (ext == ".so" || ext == ".asi" || ext == ".dll") out.push_back(name);
    }
    std::sort(out.begin(), out.end());
    return out;
}

void loadAll() {
    // what a run of an earlier build left behind
    std::error_code e;
    fs::remove_all(vh::paths::data() + "/copies", e);
    std::vector<Plugin> fresh;
    for (const auto& f : pluginFiles()) fresh.push_back(Plugin{f});
    vhLog("plugins: %zu in %s", fresh.size(), vh::paths::plugins().c_str());
    {
        std::lock_guard<std::mutex> lock(g_lock);
        g_plugins = std::move(fresh);
    }
    // loaded outside the lock: a plugin's constructor or ViceHookOnLoad may ask about plugins
    for (size_t i = 0;; i++) {
        Plugin p;
        {
            std::lock_guard<std::mutex> lock(g_lock);
            if (i >= g_plugins.size()) break;
            p = g_plugins[i];
        }
        load(p);
        std::lock_guard<std::mutex> lock(g_lock);
        if (i < g_plugins.size()) g_plugins[i] = p;
    }
}

void unloadAll() {
    std::vector<Plugin> all;
    {
        std::lock_guard<std::mutex> lock(g_lock);
        all = g_plugins;
    }
    for (auto it = all.rbegin(); it != all.rend(); ++it) unload(*it);
    std::lock_guard<std::mutex> lock(g_lock);
    g_plugins.clear();
}

Plugin* byModule(HMODULE m) {
    for (auto& p : g_plugins)
        if (m && p.module == m) return &p;
    return nullptr;
}

}  // namespace

void pluginsStart() { loadAll(); }

void pluginsTick() {
    // the plugin's times: a frame's adds to its average over about a second
    {
        std::lock_guard<std::mutex> lock(g_lock);
        const uint64_t now = nowMs();
        for (auto& p : g_plugins) {
            p.averageMs += (p.frameMs - p.averageMs) * 0.03;
            if (p.frameMs >= p.mostMs || now - p.mostAt > 2000) p.mostMs = p.frameMs, p.mostAt = now;
            if (p.averageMs > 5 && !p.slowSaid) {
                p.slowSaid = true;
                vhLog("plugin %s takes %.1f ms of a frame", p.file.c_str(), p.averageMs);
            }
            p.frameMs = 0;
        }
    }
    std::vector<HMODULE> off;
    {
        std::lock_guard<std::mutex> lock(g_lock);
        off.swap(g_switchOff);
    }
    for (HMODULE m : off) {
        Plugin copy;
        {
            std::lock_guard<std::mutex> lock(g_lock);
            Plugin* p = byModule(m);
            if (!p) continue;
            copy = *p;
        }
        unload(copy);
        std::lock_guard<std::mutex> lock(g_lock);
        for (auto& p : g_plugins)
            if (p.file == copy.file) p.handle = nullptr, p.module = nullptr, p.error = VH_PLUGIN_SWITCHED_OFF;
    }
    if (g_reload.exchange(false)) {
        vhLog("plugins: reloading");
        unloadAll();
        loadAll();
    }
}

void pluginsStop() { unloadAll(); }

void pluginFault(HMODULE module, const char* what) {
    std::string name;
    bool off = false;
    {
        std::lock_guard<std::mutex> lock(g_lock);
        Plugin* p = byModule(module);
        if (!p) return;
        name = p->file;
        off = ++p->faults == 3;
        if (off) g_switchOff.push_back(module);
    }
    vhLog("plugin %s: %s faulted", name.c_str(), what);
    if (off) {
        vhLog("plugin %s: switched off after its code faulted three times", name.c_str());
        const std::string msg = "ViceHook switched " + name + " off: its code faulted three times";
        vh::host::api->toast(vh::host::api->ctx, vh::host::utf8(msg), 8000);
    }
}

void pluginTime(HMODULE module, double ms) {
    std::lock_guard<std::mutex> lock(g_lock);
    if (Plugin* p = byModule(module)) p->frameMs += ms;
}

std::string pluginName(HMODULE module) {
    if (!module) return "";
    {
        std::lock_guard<std::mutex> lock(g_lock);
        if (Plugin* p = byModule(module)) return p->file;
    }
    Dl_info info{};
    return dladdr(module, &info) && info.dli_fname ? vh::paths::fileName(info.dli_fname) : "";
}

HMODULE moduleOf(const void* code) {
    Dl_info info{};
    return code && dladdr(code, &info) ? info.dli_fbase : nullptr;
}

VH_API void pluginsReload() { g_reload = true; }

VH_API void requestPluginReload() { g_reload = true; }

VH_API int getPluginCount() {
    std::lock_guard<std::mutex> lock(g_lock);
    return static_cast<int>(g_plugins.size());
}

VH_API int getPluginInfo(int index, char* name, int cap, uint32_t* error) {
    std::lock_guard<std::mutex> lock(g_lock);
    if (index < 0 || index >= static_cast<int>(g_plugins.size())) return -1;
    const Plugin& p = g_plugins[index];
    if (error) *error = p.error;
    return vh::copyUtf8(name, cap, p.file);
}

VH_API float getPluginTime(int index, float* most) {
    std::lock_guard<std::mutex> lock(g_lock);
    if (index < 0 || index >= static_cast<int>(g_plugins.size()) || !g_plugins[index].handle) return -1;
    if (most) *most = static_cast<float>(g_plugins[index].mostMs);
    return static_cast<float>(g_plugins[index].averageMs);
}

VH_API int getPluginNeeds(int index, char* out, int cap) {
    std::lock_guard<std::mutex> lock(g_lock);
    if (index < 0 || index >= static_cast<int>(g_plugins.size())) return -1;
    return vh::copyUtf8(out, cap, g_plugins[index].needs);
}

// nothing is set aside across runs on Linux yet: a plugin switched off is off for this run only
VH_API int turnPluginOn(const char* file) {
    if (!file) return 0;
    std::lock_guard<std::mutex> lock(g_lock);
    for (auto& p : g_plugins)
        if (p.file == file && p.error == VH_PLUGIN_SWITCHED_OFF) {
            p.error = 0;
            p.faults = 0;
            return 2;
        }
    return 0;
}

VH_API int getModAside(const char* id, char* why, int cap) {
    vh::copyUtf8(why, cap, "");
    return 0;
}
