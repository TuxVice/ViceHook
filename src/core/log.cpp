// ViceHook.log beside libViceHook.so, written again at each start, and each line mirrored to PengVIn's log for the mod.
#include "core/log.h"

#include "core/paths.h"
#include "core/vicehook.h"
#include "host/host.h"
#include "version.h"

#include <chrono>
#include <cmath>
#include <cstdarg>
#include <cstdio>
#include <ctime>
#include <mutex>
#include <set>
#include <sys/time.h>

namespace {
std::mutex g_lock;
FILE* g_file;
std::set<std::string> g_once;

void writeLine(const char* text) {
    timeval tv{};
    gettimeofday(&tv, nullptr);
    tm t{};
    localtime_r(&tv.tv_sec, &t);
    {
        std::lock_guard<std::mutex> lock(g_lock);
        if (g_file) {
            fprintf(g_file, "[%02d:%02d:%02d.%03d] %s\n", t.tm_hour, t.tm_min, t.tm_sec, static_cast<int>(tv.tv_usec / 1000), text);
            fflush(g_file);
        }
    }
    if (vh::host::api) vh::host::log(PENGVIN_LOG_INFO, text);
}

void writeV(const char* fmt, va_list ap) {
    char buf[4096];
    vsnprintf(buf, sizeof(buf), fmt, ap);
    writeLine(buf);
}
}  // namespace

namespace vh::log {

void start() {
    const std::string path = logPath();
    {
        std::lock_guard<std::mutex> lock(g_lock);
        g_file = fopen(path.c_str(), "w");
    }
    vhLog("ViceHook %s for Linux (port %d, commit %s), PengVIn mod interface %u (host table %u bytes, this build knows %zu)",
          VH_VERSION_TEXT, VH_PORT, VH_COMMIT, host::api->abi_version, host::api->size, sizeof(pengvin_host_api_t));
}

void stop() {
    std::lock_guard<std::mutex> lock(g_lock);
    if (g_file) fclose(g_file);
    g_file = nullptr;
}

std::string logPath() { return paths::dir() + "/ViceHook.log"; }

}  // namespace vh::log

void vhLog(const char* fmt, ...) {
    va_list ap;
    va_start(ap, fmt);
    writeV(fmt, ap);
    va_end(ap);
}

void vhLogOnce(const std::string& key, const char* fmt, ...) {
    {
        std::lock_guard<std::mutex> lock(g_lock);
        if (!g_once.insert(key).second) return;
    }
    va_list ap;
    va_start(ap, fmt);
    writeV(fmt, ap);
    va_end(ap);
}

uint64_t nowMs() {
    return static_cast<uint64_t>(
        std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now().time_since_epoch()).count());
}

double perfMs() {
    return std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now().time_since_epoch()).count();
}

bool finiteFor(const char* what, std::initializer_list<double> v) {
    for (double d : v)
        if (!std::isfinite(d)) {
            vhLogOnce(std::string("finite ") + what, "%s: a number is NaN or infinite, refused", what);
            return false;
        }
    return true;
}
