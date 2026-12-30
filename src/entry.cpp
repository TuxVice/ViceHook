// PengVIn's entry into ViceHook: pengvin_mod_entry checks the host, starts the log and the settings, and hands PengVIn
// the callbacks. The game's side (the engine patterns, the plugins) starts at the first tick, on the game's script
// thread, once the game runs. No C++ exception leaves a callback: PengVIn's are C.
#include "core/config.h"
#include "core/log.h"
#include "core/paths.h"
#include "core/vicehook.h"
#include "host/host.h"
#include "version.h"

#include <exception>

namespace {

bool g_started;

/** run a callback's body, with any exception it throws named in the log instead of crossing into PengVIn */
template <typename F>
void safely(const char* where, F&& f) {
    try {
        f();
    } catch (const std::exception& e) {
        vhLogOnce(std::string("exception ") + where, "%s: an exception: %s", where, e.what());
    } catch (...) {
        vhLogOnce(std::string("exception ") + where, "%s: an exception", where);
    }
}

void onTick(uintptr_t, uint32_t, double, bool playerReady) {
    safely("tick", [&] {
        if (!g_started) {
            g_started = true;
            engineStart();
            pluginsStart();
        }
        overlayTick();
        inputTick();
        gameStateTick();
        ownersTick();
        eventsTick(playerReady);
        scriptsTick();
        perfTick();
        pluginsTick();
    });
}

void onOverlay(uintptr_t, const pengvin_overlay_t* surface) { safely("overlay", [&] { overlayRender(surface); }); }

bool onKey(uintptr_t, uint8_t vk, bool down, uint16_t repeats, uint8_t modifiers) {
    bool eaten = false;
    safely("key", [&] { eaten = inputOnKey(vk, down, repeats, modifiers); });
    return eaten;
}

bool onMouse(uintptr_t, uint8_t buttons, int32_t dx, int32_t dy, int32_t wheel) {
    bool eaten = false;
    safely("mouse", [&] { eaten = inputOnMouse(buttons, dx, dy, wheel); });
    return eaten;
}

uint32_t onGamepad(uintptr_t, uint32_t slot, bool connected, pengvin_pad_t* pad) {
    uint32_t block = 0;
    safely("pad", [&] { block = inputOnGamepad(slot, connected, pad); });
    return block;
}

void onShutdown(uintptr_t) {
    safely("shutdown", [] {
        vhLog("PengVIn shuts down: plugins unload");
        pluginsStop();
        scriptsStop();
        overlayStop();
        vh::config::stop();
        vh::log::stop();
    });
}

}  // namespace

extern "C" __attribute__((visibility("default"))) bool pengvin_mod_entry(const pengvin_host_api_t* host,
                                                                         pengvin_mod_callbacks_t* callbacks) {
    if (!host || !callbacks || host->abi_version != PENGVIN_MOD_ABI_VERSION || host->size < vh::host::kMinHostSize) return false;
    bool ok = false;
    safely("entry", [&] {
        vh::host::api = host;
        vh::paths::start();
        vh::log::start();
        vhLog("ViceHook %s for Linux (port %d, %s) in %s", VH_VERSION_TEXT, VH_PORT, VH_COMMIT, vh::paths::dir().c_str());
        vhLog("PengVIn mod ABI %u, host table %u bytes", host->abi_version, host->size);
        vh::config::start();
        inputStart();
        callbacks->user = 0;
        callbacks->tick = onTick;
        callbacks->overlay = onOverlay;
        callbacks->on_key = onKey;
        callbacks->on_mouse = onMouse;
        callbacks->on_gamepad = onGamepad;
        callbacks->shutdown = onShutdown;
        ok = true;
    });
    return ok;
}
