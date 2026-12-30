// The game's native handlers in the running game, scanned once on first use, and the exe file's image for code that
// was changed in memory.
#include "natives/handlers.h"

#include "core/vicehook.h"
#include "game/patterns.h"
#include "host/host.h"

#include <dirent.h>

#include <cstring>
#include <mutex>
#include <string>
#include <vector>

namespace {

std::once_flag g_scanned;
bool g_live;                                       // the live image could be read
std::unordered_map<uint64_t, uint32_t> g_handlers;  // RVAs by id

/** the image in memory, when PengVIn has it mapped and its code and function table can be read */
bool liveImage(vh::handlers::Image* im, uint32_t* t0, uint32_t* t1, uint32_t* pdata, uint32_t* pdataSize) {
    const uintptr_t base = vh::host::gameBase();
    const size_t size = vh::host::gameSize();
    const auto& m = vh::host::api->memory;
    // the headers first, then the code and the function table they name, each known to be readable before it is read
    if (!base || size < 4096 || !m.is_readable(base, 4096)) return false;
    *im = {reinterpret_cast<const uint8_t*>(base), size};
    return vh::handlers::codeAndTable(*im, t0, t1, pdata, pdataSize) && m.is_readable(base + *t0, *t1 - *t0) &&
           m.is_readable(base + *pdata, *pdataSize);
}

void scanLive() {
    vh::handlers::Image im;
    uint32_t t0, t1, pdata, pdataSize;
    if (!liveImage(&im, &t0, &t1, &pdata, &pdataSize)) {
        vhLog("native handlers: the game image's code or function table can't be read");
        return;
    }
    g_live = vh::host::guard([&] { g_handlers = vh::handlers::scan(im, pdata, pdataSize, t0, t1); });
    if (g_live) vhLog("native handlers: %zu found in the game's code", g_handlers.size());
    else g_handlers.clear(), vhLog("native handlers: reading the game's code faulted");
}

}  // namespace

uintptr_t nativeHandler(uint64_t id) {
    std::call_once(g_scanned, scanLive);
    const auto it = g_handlers.find(id);
    return it == g_handlers.end() ? 0 : vh::host::gameBase() + it->second;
}

bool withLiveImage(const std::function<bool(const vh::handlers::Image&, const std::unordered_map<uint64_t, uint32_t>&)>& fn) {
    std::call_once(g_scanned, scanLive);
    vh::handlers::Image im;
    uint32_t t0, t1, pdata, pdataSize;
    if (!g_live || !liveImage(&im, &t0, &t1, &pdata, &pdataSize)) return false;
    bool ok = false;
    return vh::host::guard([&] { ok = fn(im, g_handlers); }) && ok;
}

bool withFileImage(const std::function<bool(const vh::handlers::Image&, const std::unordered_map<uint64_t, uint32_t>&)>& fn) {
    const std::string dir = vh::host::str(vh::host::api->title_dir);
    if (dir.empty()) return false;
    DIR* d = opendir(dir.c_str());
    if (!d) return false;
    std::vector<std::string> exes;
    while (dirent* e = readdir(d)) {
        const size_t n = strlen(e->d_name);
        if (n > 4 && strcasecmp(e->d_name + n - 4, ".exe") == 0) exes.push_back(dir + "/" + e->d_name);
    }
    closedir(d);
    for (const std::string& exe : exes) {
        std::vector<uint8_t> bytes;
        uint32_t stamp = 0;
        if (!vh::handlers::layOut(exe, &bytes, &stamp) || stamp != vh::host::api->title_timestamp ||
            bytes.size() != vh::host::gameSize())
            continue;
        const vh::handlers::Image im{bytes.data(), bytes.size()};
        uint32_t t0, t1, pdata, pdataSize;
        if (!vh::handlers::codeAndTable(im, &t0, &t1, &pdata, &pdataSize)) continue;
        return fn(im, vh::handlers::scan(im, pdata, pdataSize, t0, t1));
    }
    return false;
}
