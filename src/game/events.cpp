// The event bus (eventSubscribe, eventUnsubscribe, eventEmit; docs/PLUGINS.md "Events"), as upstream's events.cpp, and
// the game events ViceHook raises itself. An event is a name (1 to 128 bytes: letters, digits, _ : . -) and a UTF-8
// text, JSON by convention, up to 32 KiB. eventEmit may be called from any thread: the event is queued and handed to
// every subscriber on the script thread at the start of the next tick, in the order emitted. Each handler runs as its
// plugin's script and is guarded: one that faults is dropped and named in ViceHook.log.
//
// The game events on Linux: player_spawned, player_died, entered_vehicle, left_vehicle and wanted_changed. The mission
// and save events need the story scripts' layout and the autosave job, not in this port yet.
#include "core/vicehook.h"

#include <vicehook/natives.h>

#include <algorithm>
#include <cstring>
#include <deque>
#include <mutex>
#include <string>
#include <vector>

namespace {

constexpr size_t kMaxName = 128, kMaxPayload = 32 * 1024, kMaxQueue = 1024, kMaxSubs = 4096;

struct Sub {
    int id;
    HMODULE module;
    std::string name;  // "*": every event
    VhEventHandler fn;
    void* ctx;
};

struct Event {
    std::string name, json;
    HMODULE skip;  // eventEmitFrom: this module's subscriptions don't get it
};

std::mutex g_lock;
std::vector<Sub> g_subs;
std::deque<Event> g_queue;
int g_nextId = 1;
bool g_fullSaid;

bool validName(const char* s) {
    if (!s || !*s) return false;
    size_t n = 0;
    for (const char* p = s; *p; ++p, ++n) {
        const char c = *p;
        if (n >= kMaxName) return false;
        if (!((c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') || c == '_' || c == ':' ||
              c == '.' || c == '-'))
            return false;
    }
    return true;
}

bool validUtf8(const char* s, size_t n) {
    for (size_t i = 0; i < n;) {
        const unsigned char c = static_cast<unsigned char>(s[i]);
        const size_t len = c < 0x80 ? 1 : (c >> 5) == 6 ? 2 : (c >> 4) == 14 ? 3 : (c >> 3) == 30 ? 4 : 0;
        if (!len || i + len > n || (c < 0x80 && c == 0)) return false;
        for (size_t k = 1; k < len; k++)
            if ((static_cast<unsigned char>(s[i + k]) >> 6) != 2) return false;
        i += len;
    }
    return true;
}

struct Delivery {
    const Sub* sub;
    const Event* ev;
};

void deliverOne(void* p) {
    auto* d = static_cast<Delivery*>(p);
    d->sub->fn(d->ev->name.c_str(), d->ev->json.c_str(), d->sub->ctx);
}

// ---- the game events ----------------------------------------------------------------------------------------------

struct Seen {
    bool have = false;
    Entity ped;
    bool dead = false, inVehicle = false;
    int wanted = 0;
} g_seen;

void emit(const char* name, const std::string& json = "{}") { eventEmit(name, json.c_str()); }

/** on the script thread, as ViceHook's own script, only while something is subscribed */
void poll(void*) {
    const Ped ped = PLAYER::PLAYER_PED_ID();
    if (!ped.valid()) return;
    const bool dead = PED::IS_PED_DEAD_OR_DYING(ped, TRUE) != FALSE;
    const bool inVehicle = PED::GET_VEHICLE_PED_IS_USING(ped, FALSE).valid();
    const int wanted = PLAYER::GET_PLAYER_WANTED_LEVEL(ped);  // takes the player's ped here, as ViceMenu's wanted cheats do
    if (g_seen.have) {
        if (ped != g_seen.ped || (g_seen.dead && !dead)) emit("player_spawned");
        if (dead && !g_seen.dead) emit("player_died");
        if (inVehicle != g_seen.inVehicle) emit(inVehicle ? "entered_vehicle" : "left_vehicle");
        if (wanted != g_seen.wanted)
            emit("wanted_changed", "{\"level\":" + std::to_string(wanted) + ",\"was\":" + std::to_string(g_seen.wanted) + "}");
    }
    g_seen.have = true;
    g_seen.ped = ped, g_seen.dead = dead, g_seen.inVehicle = inVehicle, g_seen.wanted = wanted;
}

}  // namespace

void eventsTick(bool game) {
    std::vector<Sub> subs;
    {
        std::lock_guard<std::mutex> lock(g_lock);
        subs = g_subs;
    }
    if (subs.empty()) {
        g_seen = Seen();  // a later subscriber starts from what is then, not from a stale state
        std::lock_guard<std::mutex> lock(g_lock);
        g_queue.clear();
        return;
    }
    if (game) asScriptOf(nullptr, poll, nullptr);
    std::deque<Event> events;
    {
        std::lock_guard<std::mutex> lock(g_lock);
        events.swap(g_queue);
        g_fullSaid = false;
    }
    for (const Event& ev : events) {
        for (const Sub& s : subs) {
            if ((s.name != "*" && s.name != ev.name) || (ev.skip && s.module == ev.skip)) continue;
            {
                // unsubscribed by an earlier handler
                std::lock_guard<std::mutex> lock(g_lock);
                if (std::none_of(g_subs.begin(), g_subs.end(), [&](const Sub& x) { return x.id == s.id; })) continue;
            }
            Delivery d{&s, &ev};
            if (!asScriptOf(s.module, deliverOne, &d)) {
                vhLog("event handler %p of module %p faulted on \"%s\": unsubscribed", reinterpret_cast<void*>(s.fn),
                      s.module, ev.name.c_str());
                eventUnsubscribe(s.id);
                pluginFault(s.module, "an event handler");
            }
        }
    }
}

void eventsDrop(HMODULE module) {
    std::lock_guard<std::mutex> lock(g_lock);
    std::erase_if(g_subs, [&](const Sub& s) { return s.module == module; });
}

bool eventEmitFrom(const char* name, const char* json, HMODULE skip) {
    if (!validName(name)) return false;
    if (!json) json = "null";
    const size_t n = strlen(json);
    if (n > kMaxPayload || !validUtf8(json, n)) return false;
    std::lock_guard<std::mutex> lock(g_lock);
    if (g_subs.empty()) return true;  // nobody listens: nothing to keep
    if (g_queue.size() >= kMaxQueue) {
        if (!g_fullSaid) vhLog("events: more than %zu in one frame, \"%s\" and later ones dropped", kMaxQueue, name);
        g_fullSaid = true;
        return false;
    }
    g_queue.push_back({name, json, skip});
    return true;
}

VH_API int eventSubscribe(HMODULE module, const char* name, VhEventHandler handler, void* ctx) {
    if (!handler || !(name && (strcmp(name, "*") == 0 || validName(name)))) return 0;
    std::lock_guard<std::mutex> lock(g_lock);
    if (g_subs.size() >= kMaxSubs) return 0;
    const int id = g_nextId++;
    g_subs.push_back({id, module, name, handler, ctx});
    return id;
}

VH_API BOOL eventUnsubscribe(int id) {
    std::lock_guard<std::mutex> lock(g_lock);
    const auto it = std::find_if(g_subs.begin(), g_subs.end(), [&](const Sub& s) { return s.id == id; });
    if (it == g_subs.end()) return FALSE;
    g_subs.erase(it);
    return TRUE;
}

VH_API BOOL eventEmit(const char* name, const char* json) { return eventEmitFrom(name, json, nullptr) ? TRUE : FALSE; }
