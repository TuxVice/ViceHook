// A plugin for ViceHook for Linux: a line of text in the corner, the player's position under it, and F7 to say hello.
// Build it against the SDK and libViceHook.so, and drop Hello.so in ViceHook's plugins folder.
#include <vicehook/main.h>
#include <vicehook/natives.h>

#include <cstdio>

namespace {

bool g_hello;

/** F7 shows a notification */
void onKey(DWORD key, WORD, BYTE, BOOL, BOOL, BOOL wasDown, BOOL isUp) {
    if (key == 0x76 && !wasDown && !isUp) g_hello = true;
}

/** the script: runs on the game's script thread, one loop a frame */
void scriptMain() {
    for (;;) {
        drawRect(0.01f, 0.01f, 0.22f, 0.07f, 0x000000A0);
        drawText("Hello from ViceHook for Linux", 0.02f, 0.015f, 0.025f, 0xFFFFFFFF, 0);
        const Ped ped = PLAYER::PLAYER_PED_ID();
        if (ped.valid()) {
            const Vector3 at = ENTITY::GET_ENTITY_COORDS(ped, TRUE);
            char line[96];
            snprintf(line, sizeof(line), "%.1f  %.1f  %.1f", at.x, at.y, at.z);
            drawText(line, 0.02f, 0.045f, 0.02f, 0xC0C0C0FF, 0);
        }
        if (g_hello) {
            g_hello = false;
            showNotification("Hello from a Linux plugin");
        }
        WAIT(0);
    }
}

}  // namespace

extern "C" __attribute__((visibility("default"))) void ViceHookOnLoad() {
    scriptRegister(vhThisModule(), scriptMain);
    keyboardHandlerRegister(onKey);
    logLine("Hello: loaded");
}
