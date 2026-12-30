#include "core/paths.h"

#include "host/host.h"

#include <filesystem>

namespace vh::paths {

namespace {
std::string g_dir, g_data;
}  // namespace

void start() {
    g_data = host::str(host::api->data_dir);
    g_dir = host::str(host::api->mod_dir);
    // a loose libViceHook.so in the mods folder has no package folder: its data folder holds its files then
    if (g_dir.empty()) g_dir = g_data;
    std::error_code e;
    std::filesystem::create_directories(g_data, e);
}

const std::string& dir() { return g_dir; }

const std::string& data() { return g_data; }

std::string plugins() { return g_dir + "/plugins"; }

std::string fonts() { return g_dir + "/fonts"; }

std::string resolve(std::string_view path) {
    std::string p(path);
    for (char& c : p)
        if (c == '\\') c = '/';
    if (!p.empty() && p[0] == '/') return p;
    return g_dir + "/" + p;
}

std::string fileName(std::string_view path) {
    const size_t at = path.find_last_of("/\\");
    return std::string(at == std::string_view::npos ? path : path.substr(at + 1));
}

}  // namespace vh::paths
