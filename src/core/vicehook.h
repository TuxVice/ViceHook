// What the parts of ViceHook share with each other, as upstream's core.h. Exports are declared in sdk main.h.
#pragma once
#include <pengvin/pengvin_mod.h>
#include <vicehook/main.h>

#include <cstdint>
#include <initializer_list>
#include <string>

/** a printf-style line in ViceHook.log, from any thread */
void vhLog(const char* fmt, ...) __attribute__((format(printf, 1, 2)));

/** the same line, once for each KEY in this session */
void vhLogOnce(const std::string& key, const char* fmt, ...) __attribute__((format(printf, 2, 3)));

/** milliseconds on a steady clock */
uint64_t nowMs();

/** a steady clock in milliseconds with a fraction, for timing */
double perfMs();

// ---- scripts (scripts/scripts.cpp) ----------------------------------------------------------------------------

/** the plugin whose code runs now on the script thread: its script, keyboard handler or callback; null for none */
HMODULE callbackModule();

/** a script fiber runs now, so scriptWait can wait */
bool scriptCanWait();

/** run FN(ARG) on the script thread as MODULE's script: natives work, scriptWait doesn't; false when it faulted */
bool asScriptOf(HMODULE module, void (*fn)(void*), void* arg);

/** scriptWait(0) that keeps the script's drawing of the last frame shown while it waits */
void scriptWaitHeld();

/** the tick: start new scripts, end dead ones, hand out keys */
void scriptsTick();

/** a plugin goes: its scripts end now and its unload handlers run */
void scriptsDrop(HMODULE module);

/** every script ends, at shutdown */
void scriptsStop();

// ---- natives (natives/natives.cpp) ----------------------------------------------------------------------------

/** call a native from ViceHook's own code on the script thread; zeros when it can't */
const uint64_t* nativeCallList(uint64_t id, const uint64_t* args, int argc);

/** the last native call on this thread got an answer: not missing, refused or faulted */
bool nativeAnswered();

/** a plugin goes: its native watchers go */
void nativeWatchDrop(HMODULE module);

// ---- plugins (plugins/plugins.cpp) ----------------------------------------------------------------------------

/** load every plugin in plugins/ */
void pluginsStart();

/** the tick: a reload asked for runs at its end */
void pluginsTick();

/** every plugin's unload handlers run, at shutdown */
void pluginsStop();

/** a plugin's code faulted: the third time it is switched off */
void pluginFault(HMODULE module, const char* what);

/** time spent in a plugin's code this tick */
void pluginTime(HMODULE module, double ms);

/** the file name of the plugin at MODULE, or "" */
std::string pluginName(HMODULE module);

/** the module (load address) of the library CODE is in, or null */
HMODULE moduleOf(const void* code);

// ---- input (input/input.cpp) ----------------------------------------------------------------------------------

/** the reload and console keys from the ini, pad keys on */
void inputStart();

/** the tick: key events to the keyboard handlers, the pad read for the frame */
void inputTick();

/** a plugin goes: its pad holds and input owners go */
void inputDrop(HMODULE module);

/** the host's callbacks, on its input thread */
bool inputOnKey(uint8_t vk, bool down, uint16_t repeats, uint8_t modifiers);
bool inputOnMouse(uint8_t buttons, int32_t dx, int32_t dy, int32_t wheel);
uint32_t inputOnGamepad(uint32_t slot, bool connected, pengvin_pad_t* pad);

/** a VH_BLOCK_* is held now for this frame */
bool inputBlocked(uint32_t what);

/** input claims and owners of a plugin that goes (input/claims.cpp) */
void claimsDrop(HMODULE module);

/** what the input owner on top keeps from the game this frame, VH_BLOCK_* */
uint32_t inputOwnersBlock();

/** a plugin may read input: no other plugin's owner is above its own */
bool inputOwnerAllows(HMODULE module);

// ---- overlay (overlay/api.cpp, overlay/render.cpp) -------------------------------------------------------------

/** the tick: the frame built since the last one is shown from now on */
void overlayTick();

/** the host's overlay callback, on its HUD thread */
void overlayRender(const pengvin_overlay_t* surface);

/** a plugin goes: its layers and textures it made go */
void overlayDrop(HMODULE module);

/** the decoding worker stops, at shutdown */
void overlayStop();

/** a layer left recording on this thread ends (a script that waited) */
void overlayLayerStop();

/** the size of the game's picture in pixels; false before the first overlay frame */
bool overlaySize(float* w, float* h);

// ---- game (game/*.cpp) ----------------------------------------------------------------------------------------

/** the tick, before the scripts: the game's events, then every queued one to its subscribers */
void eventsTick(bool game);
void eventsDrop(HMODULE module);
bool eventEmitFrom(const char* name, const char* json, HMODULE skip);

/** a plugin goes: its menu pages and its hooks go */
void menuDrop(HMODULE module);
void hooksDrop(HMODULE module);

/** once a second from the tick: owner tags of entities that are gone go (game/owners.cpp) */
void ownersTick();

/** the engine's functions found by pattern (game/engine.cpp) */
void engineStart();

/** the game's state for gameState, read once a tick (game/state.cpp) */
void gameStateTick();

/** no number is NaN or infinite; else false, and WHAT's line once (core/log.cpp) */
bool finiteFor(const char* what, std::initializer_list<double> v);

// ---- misc (exports/misc.cpp) --------------------------------------------------------------------------------------

/** the tick: each plugin's time in the log every 10 s while setPerfLog is on */
void perfTick();
