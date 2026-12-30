// Is the player free (gameState; docs/PLUGINS.md "Is the player free"), as upstream's gamestate.cpp. Loading, the
// fades, the character switch, the cutscene and the shop menu come from natives, the map and the pause menu from the
// game's list of screens, so the tick reads them once a frame, and every caller on any thread gets that reading. A
// state that can't be told is left out of KNOWN: it is never given as "no".
#include "core/vicehook.h"
#include "game/engine.h"
#include "host/host.h"

#include <vicehook/natives.h>

#include <atomic>
#include <mutex>

namespace {

constexpr uint64_t kFreshMs = 250;         // a reading older than this says nothing about now
constexpr int kShopMenuBool = 1721729530;  // the shop library sets it on the player while a rack's menu is up

struct GameRead {
    int loading = -1, fadedOut = -1, fading = -1, map = -1, pauseMenu = -1, paused = -1, switching = -1, cutscene = -1,
        dead = -1, shopMenu = -1, phone = -1, menu = -1, player = -1;
};

std::atomic<bool> g_wanted{false};  // someone asked: the tick reads from now on
std::mutex g_lock;
GameRead g_read;
uint64_t g_readAt = 0;  // 0: none yet

// "pause_menu", "map"
constexpr uint32_t kScreenPause = 0x01C46AD2, kScreenMap = 0x8646B488;

/** one of the game's own screens: 1 open, 0 not, -1 without the pattern or when the check faults; the tick only */
int screenOpen(uint32_t name) {
    uint8_t open = 0;
    if (!pattern(P_UI_APP_OPEN) || !vh::host::gameCall(pattern(P_UI_APP_OPEN), &open, name)) return -1;
    return open != 0;
}

/** a plain field of the game: 1 not 0, 0, or -1 without its pattern */
template <typename T>
int fieldOn(EnginePattern p) {
    T v{};
    return pattern(p) && vh::host::read(pattern(p), &v, sizeof(v)) ? v != 0 : -1;
}

int loadingNow() { return fieldOn<uint32_t>(P_LOADING_SCREEN); }

/** paused by a script, by a black or loading screen, or by request: "no" needs all three */
int pausedNow() {
    int all = 0;
    for (EnginePattern p : {P_PAUSED_SCRIPT, P_PAUSED_SCREEN, P_PAUSE_REQUEST}) {
        const int one = fieldOn<uint8_t>(p);
        if (one > 0) return 1;
        if (one < 0) all = -1;
    }
    return all;
}

/** a native's answer, right after its call: -1 when it is missing or faulted, since its 0 says nothing then */
int answer(BOOL v) { return nativeAnswered() ? v != FALSE : -1; }

GameRead readGame() {
    GameRead r;
    r.loading = answer(DLC::GET_IS_LOADING_SCREEN_ACTIVE());
    const int in = answer(CAM::IS_SCREEN_FADED_IN()), out = answer(CAM::IS_SCREEN_FADED_OUT());
    const int fadingIn = answer(CAM::IS_SCREEN_FADING_IN()), fadingOut = answer(CAM::IS_SCREEN_FADING_OUT());
    const bool all = in >= 0 && out >= 0 && fadingIn >= 0 && fadingOut >= 0;
    // all four are 0 before the game's fades are set up
    if (all && (in || out || fadingIn || fadingOut)) r.fadedOut = out, r.fading = fadingIn || fadingOut;
    r.map = screenOpen(kScreenMap);
    r.pauseMenu = screenOpen(kScreenPause);
    r.paused = pausedNow();
    r.switching = answer(STREAMING::IS_PLAYER_SWITCH_IN_PROGRESS());
    r.cutscene = answer(AUDIO::_0x5729033625EDA6F2());
    const Ped ped = PLAYER::PLAYER_PED_ID();
    r.player = ped.valid();
    if (ped.valid()) {
        r.dead = answer(PED::IS_PED_DEAD_OR_DYING(ped, TRUE));
        r.shopMenu = answer(PED::_GET_PED_BLACKBOARD_BOOL(ped, kShopMenuBool));
    }
    return r;
}

bool freshRead(GameRead* out) {
    std::lock_guard<std::mutex> lock(g_lock);
    if (!g_readAt || nowMs() - g_readAt >= kFreshMs) return false;
    *out = g_read;
    return true;
}

void stateSet(const GameRead& r) {
    std::lock_guard<std::mutex> lock(g_lock);
    g_read = r;
    g_readAt = nowMs();
}

uint32_t stateBits(const GameRead& r, uint32_t* known) {
    uint32_t on = 0, told = 0;
    auto put = [&](int v, uint32_t bit) {
        if (v < 0) return;
        told |= bit;
        if (v) on |= bit;
    };
    put(r.loading, VH_STATE_LOADING);
    put(r.fadedOut, VH_STATE_FADED_OUT);
    put(r.fading, VH_STATE_FADING);
    put(r.map, VH_STATE_MAP);
    put(r.pauseMenu, VH_STATE_PAUSE_MENU);
    put(r.paused, VH_STATE_PAUSED);
    put(r.switching, VH_STATE_SWITCHING);
    put(r.cutscene, VH_STATE_CUTSCENE);
    put(r.dead, VH_STATE_DEAD);
    put(r.shopMenu, VH_STATE_SHOP_MENU);
    put(r.phone, VH_STATE_PHONE);
    put(r.menu, VH_STATE_MENU);
    // without these three nothing says the player is in the world, so it must not read as free
    put(r.loading < 0 || r.fadedOut < 0 || r.player != 1, VH_STATE_NOT_READY);
    if (known) *known = told;
    return on;
}

void readNow(void*) { stateSet(readGame()); }

}  // namespace

void gameStateTick() {
    if (g_wanted.load(std::memory_order_relaxed)) asScriptOf(nullptr, readNow, nullptr);
}

VH_API uint32_t gameState(uint32_t* known) {
    GameRead r;
    g_wanted = true;
    if (!freshRead(&r)) {
        if (vh::host::onScriptThread()) {  // the first call, from a script: no need to wait a frame
            r = readGame();
            stateSet(r);
        } else {
            r.loading = loadingNow();
            r.paused = pausedNow();
        }
    }
    r.menu = inputOwnerTop(nullptr, 0) != 0;  // ViceMenu holds one while it is open, as other menus do
    return stateBits(r, known);
}
