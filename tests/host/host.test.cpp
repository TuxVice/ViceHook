// libViceHook.so under a stand-in for PengVIn: loaded RTLD_LOCAL as PengVIn loads a mod, a plugin in its plugins
// folder that finds it by its soname alone, scripts on fibers, natives, events, menu pages, drawing, the reload key,
// a Windows plugin turned away, the stubs, and the shutdown.
#include "support/check.h"
#include "support/fakehost.h"

#include <vicehook/main.h>

#include <dlfcn.h>
#include <unistd.h>

#include <csignal>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <string>
#include <vector>

namespace fs = std::filesystem;

namespace {

void* g_lib;

/** an export of the library, by name */
void* sym(const char* name) {
    void* p = dlsym(g_lib, name);
    if (!p) std::fprintf(stderr, "no export %s\n", name), std::abort();
    return p;
}

// the export called by its own type, unevaluated, so the test links against nothing of the library's
#define VH(name) reinterpret_cast<decltype(&name)>(sym(#name))

// an address nothing is mapped at, kept from the optimiser
volatile int* volatile g_bad = reinterpret_cast<volatile int*>(uintptr_t{0x10});

/** a guarded call's own guard around a fault, and what came back */
struct Nest {
    BOOL inner = TRUE;
    int signal = 0;
    bool after = false;
};

std::string g_lastFrame;
int g_events;

void onFrame(const char*, const char* json, void*) {
    g_lastFrame = json;
    g_events++;
}

std::string readAll(const std::string& path) {
    std::ifstream in(path);
    return {std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>()};
}

}  // namespace

int main(int argc, char** argv) {
    if (argc < 4) {
        std::fprintf(stderr, "usage: test_host libViceHook.so testplugin.so source-dir\n");
        return 2;
    }
    const std::string source = argv[3];

    // the package folder: the plugin, a windows plugin, the fonts
    char tmpl[] = "/tmp/vicehook-test-XXXXXX";
    const std::string dir = mkdtemp(tmpl);
    fs::create_directories(dir + "/plugins");
    fs::copy_file(argv[2], dir + "/plugins/TestPlugin.so");
    std::ofstream(dir + "/plugins/Windows.asi", std::ios::binary) << "MZ\x90\x00 a windows plugin";
    fs::copy(source + "/assets/fonts", dir + "/fonts");

    // loaded as PengVIn loads a mod
    g_lib = dlopen(argv[1], RTLD_NOW | RTLD_LOCAL);
    CHECK(g_lib != nullptr);
    if (!g_lib) {
        std::fprintf(stderr, "%s\n", dlerror());
        RESULT();
    }
    auto entry = reinterpret_cast<pengvin_mod_entry_fn>(dlsym(g_lib, PENGVIN_MOD_ENTRY_SYMBOL));
    CHECK(entry != nullptr);
    pengvin_mod_callbacks_t cb{};
    cb.size = sizeof(cb);
    const pengvin_host_api_t* host = fake::host(dir);

    // an old host is refused
    pengvin_host_api_t old = *host;
    old.size = 100;
    CHECK(!entry(&old, &cb));
    CHECK(entry(host, &cb));
    CHECK(cb.tick && cb.overlay && cb.on_key && cb.shutdown);

    // the test listens as a plugin would, with no module
    CHECK(VH(eventSubscribe)(nullptr, "test:frame", onFrame, nullptr) > 0);

    // the first tick loads the plugins, the next ones run the script
    for (int i = 0; i < 4; i++) fake::tick(cb);
    CHECK(VH(getPluginCount)() == 2);
    char name[64];
    uint32_t error = 1;
    CHECK(VH(getPluginInfo)(0, name, sizeof(name), &error) > 0);
    CHECK(std::string(name) == "TestPlugin.so" && error == 0);
    CHECK(VH(getPluginInfo)(1, name, sizeof(name), &error) > 0);
    CHECK(std::string(name) == "Windows.asi" && error == 193);
    char needs[256];
    CHECK(VH(getPluginNeeds)(1, needs, sizeof(needs)) > 0 && std::strstr(needs, "Windows plugin"));

    // the script ran on its fiber, called natives and its events came through
    CHECK(fake::fibersAlive() == 1);
    CHECK(g_events >= 2);
    CHECK(g_lastFrame.find("\"ped\":7") != std::string::npos);
    CHECK(g_lastFrame.find("\"x\":1") != std::string::npos);

    // a key reaches the plugin's handler at the next tick
    CHECK(!cb.on_key(cb.user, 'K', true, 0, 0));
    cb.on_key(cb.user, 'K', false, 0, 0);
    fake::tick(cb);
    fake::tick(cb);
    CHECK(g_lastFrame.find("\"keys\":1") != std::string::npos);

    // its menu page
    int pages[4];
    CHECK(VH(menuPageList)(pages, 4) == 1);
    char title[64];
    CHECK(VH(menuPageInfo)(pages[0], title, sizeof(title)) == 0 && std::string(title) == "Test page");

    // a frame's drawing: a rect, text as a mesh from the atlas, a rounded gradient as a mesh
    const fake::Drawn d = fake::overlay(cb, 1920, 1080);
    CHECK(d.rects >= 1);
    CHECK(d.meshes >= 2);
    CHECK(d.canvasesMade == 1);
    CHECK(d.uploads >= 1);
    CHECK(VH(getTextWidth)("Test plugin", 0.03f) > 0);
    CHECK(VH(getTextHeight)("a\nb", 0.03f, 0) > 0.06f);

    // windows families are the bundled faces, whatever is installed: the same number for the same family and weight
    const int segoe = VH(createFont)("Segoe UI", 700, FALSE);
    CHECK(segoe >= 64 && VH(createFont)("segoe ui", 700, FALSE) == segoe);
    CHECK(VH(createFont)("Georgia", 400, FALSE) >= 64 && VH(createFont)("Bahnschrift Light", 0, FALSE) >= 64);
    CHECK(VH(createFont)("Impact", 400, TRUE) >= 64 && VH(createFont)("Arial Black", 900, FALSE) >= 64);
    CHECK(VH(getTextWidthFont)("Test plugin", 0.03f, segoe) > 0);

    // the reload key: eaten, and the plugin comes back with a new script
    CHECK(cb.on_key(cb.user, 0x2D, true, 0, 0));
    fake::tick(cb);
    const int before = g_events;
    for (int i = 0; i < 3; i++) fake::tick(cb);
    CHECK(VH(getPluginCount)() == 2);
    CHECK(g_events > before);
    CHECK(fake::fibersAlive() == 1);
    CHECK(g_lastFrame.find("\"keys\":0") != std::string::npos);
    CHECK(VH(menuPageList)(pages, 4) == 1);

    // the stubs: there, harmless, and getHookFeature knows them
    CHECK(VH(hudObjective)("x", 1000) == FALSE);
    CHECK(VH(getHookFeature)("hudObjective") == 0);
    CHECK(VH(getHookFeature)("drawRect") == 1);
    CHECK(VH(getHookFeature)("noSuchExport") == -1);
    CHECK(VH(getHookVersion)() == 0x002600);
    char why[64];
    CHECK(VH(catalogGetError)(why, sizeof(why)) > 0);

    // faults (linux only): one is caught, with its signal, and guards nest
    int ran = 0, sig = -1;
    CHECK(VH(faultGuard)([](void* p) { *static_cast<int*>(p) = 1; }, &ran, &sig) && ran == 1 && sig == 0);
    CHECK(!VH(faultGuard)([](void*) { *g_bad = 1; }, nullptr, &sig) && sig == SIGSEGV);
    Nest nest;
    CHECK(VH(faultGuard)(
        [](void* p) {
            auto* n = static_cast<Nest*>(p);
            n->inner = VH(faultGuard)([](void*) { (void)*g_bad; }, nullptr, &n->signal);
            n->after = true;
        },
        &nest, nullptr));
    CHECK(!nest.inner && nest.signal == SIGSEGV && nest.after);
    CHECK(g_lastFrame.find("\"guard\":1") != std::string::npos);

    // code within reach of the game (linux only): made, written only over the bytes expected, run, then freed
    void* code = VH(codeAlloc)(100, TRUE);
    CHECK(code != nullptr);
    const uint8_t ret42[] = {0xB8, 0x2A, 0x00, 0x00, 0x00, 0xC3};  // mov eax, 42; ret
    const uint8_t zeros[sizeof(ret42)] = {};
    CHECK(!VH(codeWrite)(code, ret42, sizeof(ret42), ret42));
    CHECK(VH(codeWrite)(code, ret42, sizeof(ret42), zeros));
    CHECK(VH(codeProtect)(code, 4096, 0x20) && !VH(codeProtect)(code, 4096, 0x02));
    CHECK(reinterpret_cast<int (*)()>(code)() == 42);
    const std::vector<uint8_t> rets(200, 0xC3);  // more than one of the host's patches
    CHECK(VH(codeWrite)(static_cast<uint8_t*>(code) + 16, rets.data(), rets.size(), nullptr));
    CHECK(static_cast<uint8_t*>(code)[16] == 0xC3 && static_cast<uint8_t*>(code)[215] == 0xC3);
    CHECK(!VH(codeWrite)(&ran, ret42, sizeof(ret42), nullptr));
    CHECK(!VH(codeWrite)(code, rets.data(), 5000, nullptr));
    CHECK(VH(codeFree)(code) && !VH(codeFree)(code));
    CHECK(VH(getHookFeature)("faultGuard") == 1 && VH(getHookFeature)("codeWrite") == 1);

    // the host's regions table as VirtualQuery gives it (linux only): all of the fake host's memory is read-write data
    VhRegion region{};
    CHECK(VH(memRegion)(&ran, &region));
    CHECK(region.base == reinterpret_cast<void*>(reinterpret_cast<uintptr_t>(&ran) & ~uintptr_t{0xFFF}));
    CHECK(region.allocationBase == region.base && region.regionSize == size_t{1} << 30);
    CHECK(region.state == 0x1000 && region.protect == 0x04 && region.type == 0x20000);
    CHECK(!VH(memRegion)(&ran, nullptr));

    // the window as the overlay last drew on it, and no game tls on the test's thread (linux only)
    int width = 0, height = 0;
    CHECK(VH(getWindowSize)(&width, &height) && width == 1920 && height == 1080);
    CHECK(VH(getGameTls)() == nullptr);

    // switched off in ViceHook.ini: listed, not loaded, and back once it's out of the list
    const std::string ini = dir + "/ViceHook.ini";
    std::ofstream(ini) << "[plugins]\noff = Other.so, testplugin\n";
    usleep(600 * 1000);  // the ini is looked at again every half second
    VH(pluginsReload)();
    for (int i = 0; i < 4; i++) fake::tick(cb);
    CHECK(VH(getPluginCount)() == 2);
    CHECK(VH(getPluginInfo)(0, name, sizeof(name), &error) > 0 && error == VH_PLUGIN_OFF);
    CHECK(VH(getPluginNeeds)(0, needs, sizeof(needs)) > 0 && std::strstr(needs, "[plugins] off"));
    CHECK(fake::fibersAlive() == 0);
    std::ofstream(ini) << "[plugins]\noff =\n";
    usleep(600 * 1000);
    VH(pluginsReload)();
    for (int i = 0; i < 4; i++) fake::tick(cb);
    CHECK(VH(getPluginInfo)(0, name, sizeof(name), &error) > 0 && error == 0);
    CHECK(fake::fibersAlive() == 1);

    // settings through the plugin's own ini
    CHECK(VH(setHookKey)(VH_KEY_RELOAD, 0x75));
    CHECK(VH(getHookKey)(VH_KEY_RELOAD) == 0x75);
    CHECK(VH(resetHookKeys)());

    // the shutdown: the plugin goes, the log names what happened
    cb.shutdown(cb.user);
    const std::string log = readAll(dir + "/ViceHook.log");
    CHECK(log.find("plugin TestPlugin.so loaded") != std::string::npos);
    CHECK(log.find("Windows.asi") != std::string::npos);
    CHECK(log.find("hudObjective: not in ViceHook for Linux yet") != std::string::npos);
    CHECK(log.find("no installed font") == std::string::npos);
    CHECK(log.find("codeWrite: 6 bytes") != std::string::npos && log.find("not the ones expected") != std::string::npos);
    CHECK(!fake::logged().empty());

    if (!vh::test::failures) fs::remove_all(dir);
    else std::fprintf(stderr, "kept %s\n", dir.c_str());
    RESULT();
}
