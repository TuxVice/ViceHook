// The plugin the host test loads: a script that draws, calls a native and runs a guarded lambda each frame and says so
// with an event, a keyboard handler, and a menu page. It links against libViceHook.so as any plugin does.
#include <vicehook/main.h>
#include <vicehook/natives.h>

#include <string>

namespace {

int g_frames;
int g_keys;
int g_guarded;

void onKey(DWORD key, WORD, BYTE, BOOL, BOOL, BOOL, BOOL isUp) {
    if (key == 'K' && !isUp) g_keys++;
}

void scriptMain() {
    for (;;) {
        g_frames++;
        drawRect(0.1f, 0.1f, 0.2f, 0.1f, 0x000000C0);
        drawText("Test plugin", 0.1f, 0.1f, 0.03f, 0xFFFFFFFF, 0);
        drawGradient(0.1f, 0.3f, 0.2f, 0.1f, 0xFF0000FF, 0x0000FFFF, 0, 0.01f, 0);
        const Ped ped = PLAYER::PLAYER_PED_ID();
        const Vector3 at = ENTITY::GET_ENTITY_COORDS(ped, TRUE);
        const BOOL guarded = vhGuard([&] { g_guarded++; });
        const std::string json = "{\"frames\":" + std::to_string(g_frames) + ",\"ped\":" + std::to_string(ped.a) +
                                 ",\"x\":" + std::to_string(static_cast<int>(at.x)) + ",\"keys\":" + std::to_string(g_keys) + ",\"guard\":" + std::to_string(guarded && g_guarded == g_frames) + "}";
        eventEmit("test:frame", json.c_str());
        WAIT(0);
    }
}

}  // namespace

extern "C" __attribute__((visibility("default"))) void ViceHookOnLoad() {
    scriptRegister(vhThisModule(), scriptMain);
    keyboardHandlerRegister(onKey);
    menuPageAdd(vhThisModule(), "Test page");
}
