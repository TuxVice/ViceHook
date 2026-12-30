#include "core/config.h"

#include "core/ini.h"
#include "core/paths.h"
#include "core/strings.h"
#include "core/vicehook.h"

#include <sys/stat.h>

#include <condition_variable>
#include <cstdio>
#include <ctime>
#include <fstream>
#include <map>
#include <mutex>
#include <sstream>
#include <thread>
#include <vector>

namespace vh::config {

namespace {

constexpr uint64_t kLook = 500, kDelay = 250;  // ms: between looks at a file on disk, from a set to its save
constexpr size_t kMaxIni = 4u << 20, kMaxLog = 1u << 20;

struct Stamp {
    int64_t mtime = -1, size = -1;
    bool operator==(const Stamp&) const = default;
};

struct File {
    ini::Text text;
    Stamp stamp;
    uint64_t lookedAt = 0, dirtySince = 0;
    bool dirty = false;
    int version = 0;
};

struct Log {
    std::vector<std::string> lines;
    size_t bytes = 0;
    int dropped = 0;
};

std::mutex g_lock;
std::condition_variable g_wake;
std::map<std::string, File> g_files;
std::map<std::string, Log> g_logs;
std::thread g_worker;
bool g_stop;

Stamp stampOf(const std::string& path) {
    struct stat st{};
    if (stat(path.c_str(), &st) != 0) return {};
    return {static_cast<int64_t>(st.st_mtim.tv_sec) * 1000000000 + st.st_mtim.tv_nsec, static_cast<int64_t>(st.st_size)};
}

std::string readAll(const std::string& path) {
    std::ifstream in(path, std::ios::binary);
    std::ostringstream s;
    s << in.rdbuf();
    std::string t = s.str();
    if (t.size() > kMaxIni) t.clear();
    // a UTF-8 byte order mark at the start is no part of the first key
    if (t.rfind("\xEF\xBB\xBF", 0) == 0) t.erase(0, 3);
    return t;
}

/** the file's entry, read afresh when it changed on disk and has no change of ours waiting */
File& fileOf(const std::string& path) {
    auto [it, fresh] = g_files.try_emplace(path);
    File& f = it->second;
    const uint64_t now = nowMs();
    if (fresh || (!f.dirty && now - f.lookedAt >= kLook)) {
        f.lookedAt = now;
        const Stamp st = stampOf(path);
        if (fresh || !(st == f.stamp)) {
            if (!fresh) f.version++;
            f.text = ini::Text(st.size >= 0 ? readAll(path) : "");
            f.stamp = st;
        }
    }
    return f;
}

void saveFile(const std::string& path, File& f) {
    const std::string tmp = path + ".tmp";
    {
        std::ofstream out(tmp, std::ios::binary | std::ios::trunc);
        out << f.text.text();
        if (!out) {
            vhLogOnce("ini save " + path, "config: couldn't write %s", path.c_str());
            return;
        }
    }
    if (std::rename(tmp.c_str(), path.c_str()) != 0) {
        vhLogOnce("ini rename " + path, "config: couldn't save %s", path.c_str());
        return;
    }
    f.dirty = false;
    f.stamp = stampOf(path);
}

void writeLog(const std::string& path, Log& l) {
    struct stat st{};
    if (stat(path.c_str(), &st) == 0 && static_cast<size_t>(st.st_size) > kMaxLog) {
        std::string old = path;
        const size_t dot = old.rfind(".log");
        old = dot == std::string::npos ? old + ".old" : old.substr(0, dot) + ".old.log";
        std::rename(path.c_str(), old.c_str());
    }
    FILE* f = fopen(path.c_str(), "a");
    if (!f) return;
    for (const auto& line : l.lines) fputs(line.c_str(), f);
    if (l.dropped) fprintf(f, "(%d lines left out: too many waited)\n", l.dropped);
    fclose(f);
    l = Log{};
}

/** the worker: saves that are due and every log's waiting lines */
void work(bool all) {
    const uint64_t now = nowMs();
    for (auto& [path, f] : g_files)
        if (f.dirty && (all || now - f.dirtySince >= kDelay)) saveFile(path, f);
    for (auto& [path, l] : g_logs)
        if (!l.lines.empty() || l.dropped) writeLog(path, l);
}

void loop() {
    std::unique_lock<std::mutex> lock(g_lock);
    while (!g_stop) {
        g_wake.wait_for(lock, std::chrono::milliseconds(kDelay));
        work(false);
    }
    work(true);
}

}  // namespace

void start() {
    std::lock_guard<std::mutex> lock(g_lock);
    g_stop = false;
    if (!g_worker.joinable()) g_worker = std::thread(loop);
}

void stop() {
    {
        std::lock_guard<std::mutex> lock(g_lock);
        g_stop = true;
    }
    g_wake.notify_all();
    if (g_worker.joinable()) g_worker.join();
}

std::optional<std::string> get(const std::string& path, const std::string& section, const std::string& key) {
    std::lock_guard<std::mutex> lock(g_lock);
    return fileOf(path).text.get(section, key);
}

bool set(const std::string& path, const std::string& section, const std::string& key, const std::string* value) {
    std::lock_guard<std::mutex> lock(g_lock);
    File& f = fileOf(path);
    ini::Text next = f.text;
    if (!next.set(section, key, value)) return false;
    if (next.text() == f.text.text()) return true;
    f.text = std::move(next);
    if (!f.dirty) f.dirtySince = nowMs();
    f.dirty = true;
    g_wake.notify_all();
    return true;
}

int version(const std::string& path) {
    std::lock_guard<std::mutex> lock(g_lock);
    return fileOf(path).version;
}

bool log(const std::string& path, const std::string& text) {
    if (text.size() > kMaxLog) return false;
    const time_t t = time(nullptr);
    tm lt{};
    localtime_r(&t, &lt);
    char stamp[32];
    strftime(stamp, sizeof(stamp), "%Y-%m-%d %H:%M:%S ", &lt);
    std::string line = stamp + text + "\n";
    std::lock_guard<std::mutex> lock(g_lock);
    Log& l = g_logs[path];
    if (l.bytes + line.size() > kMaxLog) {
        l.dropped++;
        return false;
    }
    l.bytes += line.size();
    l.lines.push_back(std::move(line));
    return true;
}

std::string hookIni() { return paths::dir() + "/ViceHook.ini"; }

}  // namespace vh::config

// ---- the exports: <plugin>.ini and <plugin>.log beside the plugin the call comes from ------------------------

namespace {

/** the plugin's file with EXT in place of .so, or "" for code that is no plugin's */
std::string ownFile(const void* code, const char* ext) {
    Dl_info info{};
    if (!code || !dladdr(code, &info) || !info.dli_fname || !info.dli_fname[0]) return "";
    std::string path = info.dli_fname;
    const size_t slash = path.rfind('/');
    const size_t dot = path.rfind('.');
    if (dot == std::string::npos || (slash != std::string::npos && dot < slash)) return "";
    path = path.substr(0, dot) + ext;
    // a plugin runs from a copy in the data folder: its files are beside the original in plugins/
    const std::string copies = vh::paths::data() + "/copies/";
    if (path.rfind(copies, 0) == 0) {
        std::string name = path.substr(copies.size());
        const size_t dash = name.rfind('~');
        if (dash != std::string::npos) name = name.substr(0, dash) + ext;
        path = vh::paths::plugins() + "/" + name;
    }
    // ViceHook's own files are no plugin's to change
    const std::string name = vh::paths::fileName(path);
    if (name == "ViceHook.ini" || name == "libViceHook.ini" || name == "ViceHook.log") return "";
    return path;
}

std::string sectionOf(const char* section) { return section ? section : ""; }

int give(const std::optional<std::string>& v, const char* def, char* out, int cap) {
    if (v) return vh::copyUtf8(out, cap, *v);
    if (!def) {
        if (out && cap > 0) out[0] = 0;
        return -1;
    }
    return vh::copyUtf8(out, cap, def);
}

std::optional<std::string> valueAt(const void* code, const char* section, const char* key) {
    const std::string path = ownFile(code, ".ini");
    if (path.empty() || !key) return std::nullopt;
    return vh::config::get(path, sectionOf(section), key);
}

}  // namespace

VH_API int configGetInt(const char* section, const char* key, int def) {
    const auto v = valueAt(__builtin_return_address(0), section, key);
    const auto n = v ? vh::ini::toInt(*v) : std::nullopt;
    return n ? static_cast<int>(*n) : def;
}

VH_API float configGetFloat(const char* section, const char* key, float def) {
    const auto v = valueAt(__builtin_return_address(0), section, key);
    const auto n = v ? vh::ini::toFloat(*v) : std::nullopt;
    return n ? static_cast<float>(*n) : def;
}

VH_API BOOL configGetBool(const char* section, const char* key, BOOL def) {
    const auto v = valueAt(__builtin_return_address(0), section, key);
    const auto b = v ? vh::ini::toBool(*v) : std::nullopt;
    return b ? (*b ? TRUE : FALSE) : def;
}

VH_API int configGetString(const char* section, const char* key, const char* def, char* out, int cap) {
    return give(valueAt(__builtin_return_address(0), section, key), def, out, cap);
}

VH_API BOOL configSet(const char* section, const char* key, const char* value) {
    const std::string path = ownFile(__builtin_return_address(0), ".ini");
    if (path.empty() || !key) return FALSE;
    const std::string v = value ? value : "";
    return vh::config::set(path, sectionOf(section), key, value ? &v : nullptr) ? TRUE : FALSE;
}

VH_API int configVersion() {
    const std::string path = ownFile(__builtin_return_address(0), ".ini");
    return path.empty() ? 0 : vh::config::version(path);
}

VH_API BOOL modLog(const char* utf8) {
    const std::string path = ownFile(__builtin_return_address(0), ".log");
    return !path.empty() && utf8 && vh::config::log(path, utf8) ? TRUE : FALSE;
}

namespace {
/** a path a mod may name itself: a full path to an .ini or .log, not one of ViceHook's own */
std::string namedFile(const char* path, const char* ext) {
    if (!path || path[0] != '/') return "";
    std::string p = path;
    if (p.size() < 5 || p.compare(p.size() - 4, 4, ext) != 0 || p.find("/../") != std::string::npos) return "";
    const std::string name = vh::paths::fileName(p);
    if (name == "ViceHook.ini" || name == "ViceHook.log") return "";
    return p;
}
}  // namespace

VH_API int configGetStringIn(const char* iniPath, const char* section, const char* key, const char* def, char* out, int cap) {
    const std::string path = namedFile(iniPath, ".ini");
    if (path.empty() || !key) return give(std::nullopt, def, out, cap);
    return give(vh::config::get(path, sectionOf(section), key), def, out, cap);
}

VH_API BOOL configSetIn(const char* iniPath, const char* section, const char* key, const char* value) {
    const std::string path = namedFile(iniPath, ".ini");
    if (path.empty() || !key) return FALSE;
    const std::string v = value ? value : "";
    return vh::config::set(path, sectionOf(section), key, value ? &v : nullptr) ? TRUE : FALSE;
}

VH_API int configVersionIn(const char* iniPath) {
    const std::string path = namedFile(iniPath, ".ini");
    return path.empty() ? 0 : vh::config::version(path);
}

VH_API BOOL modLogIn(const char* logPath, const char* utf8) {
    const std::string path = namedFile(logPath, ".log");
    return !path.empty() && utf8 && vh::config::log(path, utf8) ? TRUE : FALSE;
}
