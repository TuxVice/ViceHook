// A vehicle's parts: getVehicleParts, addVehiclePart and removeVehiclePart, as upstream's vehparts.cpp. Every look
// in this game is a part (the paint, rims, tints, neon, liveries, body and performance parts); a vehicle keeps the
// ones it has in a list in its part component, and the add-a-part native puts a part on through it.
//
// Nothing is a fixed address: the functions and offsets are read out of the add-a-part and remove-a-part handlers
// (game/handlers.cpp), in the image in memory or, when that code was changed, in the exe file. The game adds and
// removes only records marked "alone" (+0x19 = 1): presets and plain parts. For the parts a preset stands for, the
// records concerned are marked alone for that one call, under the natives' lock, and put back after.
#include "core/vicehook.h"
#include "game/paint.h"
#include "host/host.h"
#include "natives/handlers.h"

#include <vicehook/main.h>

#include <cstring>

namespace {

using vh::handlers::Image;
using vh::handlers::kAddPart;
using vh::handlers::kRemovePart;

using LockFn = void(__attribute__((ms_abi)) *)(uint8_t*);
using LookupFn = uint8_t*(__attribute__((ms_abi)) *)(const Entity*);
using CompFn = uint8_t*(__attribute__((ms_abi)) *)(uint32_t);
using ApplyFn = void(__attribute__((ms_abi)) *)(uint8_t* comp, uint8_t* record, uint32_t, uint8_t expand);
using RemoveFn = void(__attribute__((ms_abi)) *)(uint8_t* comp, uint32_t id, uint32_t);

vh::handlers::VehPartsCode g_d;
int g_state;  // 0 not tried, 1 ready, -1 off

constexpr uint32_t kMaxList = 4096;  // more than any vehicle has: a larger count is not a list

/** an RVA of the game image as an address */
template <typename T = uint8_t*>
T at(uint32_t rva) {
    return reinterpret_cast<T>(vh::host::gameBase() + rva);
}

bool ready() {
    if (g_state) return g_state > 0;
    const char* why = "the game's code can't be read";
    const auto decode = [&](const Image& im, const std::unordered_map<uint64_t, uint32_t>& h) {
        const auto add = h.find(kAddPart), remove = h.find(kRemovePart);
        return vh::handlers::decodeVehParts(im, add == h.end() ? 0 : add->second, remove == h.end() ? 0 : remove->second, &g_d, &why);
    };
    bool ok = withLiveImage(decode);
    if (!ok) {
        const char* live = why;
        ok = withFileImage(decode);
        if (ok) vhLog("vehicle parts: in memory %s: read from the game's exe file instead", live);
        else why = live;
    }
    g_state = ok ? 1 : -1;
    if (ok) vhLog("vehicle parts: list at +0x%X of the part component", g_d.list);
    else vhLog("vehicle parts: off: %s", why);
    return ok;
}

/** the vehicle's part component, or null; under the natives' lock */
uint8_t* componentOf(const Entity& v) {
    uint8_t* obj = at<LookupFn>(g_d.lookup)(&v);
    return obj ? at<CompFn>(g_d.comp)(*reinterpret_cast<uint32_t*>(obj + g_d.objId)) : nullptr;
}

uint32_t idOf(const uint8_t* record) { return *reinterpret_cast<const uint32_t*>(record + 0x20); }

/** the records of a "waiting" list object, or 0 of them */
uint32_t waiting(uint8_t* comp, uint32_t off, uint8_t*** records) {
    uint8_t* o = *reinterpret_cast<uint8_t**>(comp + off);
    if (!o) return 0;
    const uint32_t n = *reinterpret_cast<uint32_t*>(o + 0xC);
    *records = reinterpret_cast<uint8_t**>(o + 0x10);
    return n <= kMaxList ? n : 0;
}

int readParts(const Entity& v, uint32_t* out, int cap) {
    uint8_t* comp = componentOf(v);
    if (!comp) return -1;
    const uint32_t n = *reinterpret_cast<uint32_t*>(comp + g_d.count);
    if (n > kMaxList) return -1;
    uint8_t** list = *reinterpret_cast<uint8_t***>(comp + g_d.list);
    int got = 0;
    const auto put = [&](uint32_t id) {
        for (int i = 0; i < got && i < cap; i++)
            if (out[i] == id) return;
        if (got < cap) out[got] = id;
        got++;
    };
    uint8_t** rm = nullptr;
    const uint32_t nrm = waiting(comp, g_d.pendingRemove, &rm);
    const auto leaving = [&](uint32_t id) {
        for (uint32_t i = 0; i < nrm; i++)
            if (rm[i] && idOf(rm[i]) == id) return true;
        return false;
    };
    for (uint32_t i = 0; i < n; i++)
        if (list[i] && !leaving(idOf(list[i]))) put(idOf(list[i]));
    uint8_t** add = nullptr;
    const uint32_t nadd = waiting(comp, g_d.pendingAdd, &add);
    for (uint32_t i = 0; i < nadd; i++)
        if (add[i]) put(idOf(add[i]));
    return got;
}

/** the catalogue record of part ID, or null */
uint8_t* recordOf(uint32_t id) {
    uint8_t* cat = *at<uint8_t**>(g_d.catalogue);
    uint8_t* base = *at<uint8_t**>(g_d.recordBase);
    if (!cat || !base || !id) return nullptr;
    const uint32_t n = *reinterpret_cast<uint32_t*>(cat + 0x14);
    const uint32_t* offs = *reinterpret_cast<uint32_t**>(cat + 0x18);
    for (uint32_t i = 0; i < n; i++) {
        uint8_t* rec = offs[i] ? base + offs[i] : nullptr;
        if (rec && idOf(rec) == id) return rec;
    }
    return nullptr;
}

/** the byte at A can be written in place: read-write, as upstream asks of a record before marking it */
bool writable(const uint8_t* a) {
    pengvin_memory_region_t mi{};
    mi.size = sizeof(mi);
    const auto& r = vh::host::api->regions;
    return r.query(r.ctx, reinterpret_cast<uintptr_t>(a), &mi) && mi.state == PENGVIN_MEM_COMMIT && !(mi.protect & (0x100 | 0x01)) &&
           (mi.protect & (0x04 | 0x40));  // PAGE_READWRITE, PAGE_EXECUTE_READWRITE; not a guard or no-access page
}

/** records whose "alone" mark is set for one call, put back by unmark */
struct Marked {
    uint8_t* rec[kMaxList];
    uint8_t was[kMaxList];
    uint32_t n = 0;
};
Marked g_marked;  // only under the natives' lock, on the script thread

void mark(uint8_t* rec) {
    if (!rec || rec[0x19] == 1 || g_marked.n >= kMaxList || !writable(rec + 0x19)) return;
    g_marked.rec[g_marked.n] = rec, g_marked.was[g_marked.n] = rec[0x19], g_marked.n++;
    rec[0x19] = 1;
}

void unmark() {
    while (g_marked.n) g_marked.n--, g_marked.rec[g_marked.n][0x19] = g_marked.was[g_marked.n];
}

bool addPart(const Entity& v, uint32_t id) {
    uint8_t* comp = componentOf(v);
    uint8_t* rec = recordOf(id);
    if (!comp || !rec) return false;
    // the native adds only a record marked alone, and expands it into the parts it stands for. the others go on as that
    // expansion puts them on: unexpanded. the part in the slot comes off through the game's remove, which needs it
    // marked alone too: every part the vehicle has is, for this call
    const bool expand = rec[0x19] == 1;
    const uint32_t n = *reinterpret_cast<uint32_t*>(comp + g_d.count);
    uint8_t** list = *reinterpret_cast<uint8_t***>(comp + g_d.list);
    for (uint32_t i = 0; i < n && n <= kMaxList; i++) mark(list[i]);
    at<ApplyFn>(g_d.apply)(comp, rec, 0, expand);
    return true;
}

bool removePart(const Entity& v, uint32_t id) {
    uint8_t* comp = componentOf(v);
    uint8_t* rec = recordOf(id);
    if (!comp || !rec) return false;
    mark(rec);
    at<RemoveFn>(g_d.remove)(comp, id, 0);
    return true;
}

/**
 * run FN under the natives' lock: a fault inside gives FAILED, and the marked records and the lock are given back
 * either way. script thread only
 */
template <class F>
int locked(F fn, int failed) {
    if (!vh::host::gameCallVoid(at<uintptr_t>(g_d.lockFn), at(g_d.lock))) {
        vhLogOnce("vehicle parts lock", "vehicle parts: taking the natives' lock faulted");
        return failed;
    }
    int r = failed;
    uint32_t signal = 0;
    auto run = [&] { r = fn(); };
    if (!vh::host::guarded([](void* p) { (*static_cast<decltype(run)*>(p))(); }, &run, &signal)) {
        r = failed;
        vhLog("vehicle parts: faulted (signal %u)", signal);
    }
    vh::host::guard([] { unmark(); });
    vh::host::gameCallVoid(at<uintptr_t>(g_d.unlockFn), at(g_d.lock));
    return r;
}

bool callable(const Entity& v) { return vh::host::onScriptThread() && v.valid() && ready(); }

}  // namespace

VH_API int getVehicleParts(Vehicle vehicle, uint32_t* out, int cap) {
    if (cap < 0 || (cap && !out) || !callable(vehicle)) return -1;
    return locked([&] { return readParts(vehicle, out, cap); }, -1);
}

VH_API BOOL addVehiclePart(Vehicle vehicle, uint32_t part) {
    if (!callable(vehicle)) return FALSE;
    return locked([&] { return addPart(vehicle, part) ? 1 : 0; }, 0) ? TRUE : FALSE;
}

VH_API BOOL removeVehiclePart(Vehicle vehicle, uint32_t part) {
    if (!callable(vehicle)) return FALSE;
    return locked([&] { return removePart(vehicle, part) ? 1 : 0; }, 0) ? TRUE : FALSE;
}

VH_API BOOL paintNearest(int slot, uint32_t rgb, uint32_t* part, uint32_t* colour, float* distance) {
    return vh::paint::nearest(slot, rgb, part, colour, distance) ? TRUE : FALSE;
}

VH_API BOOL vehiclePaintNearest(Vehicle vehicle, int slot, uint32_t rgb, uint32_t* part, uint32_t* colour, float* distance) {
    uint32_t p = 0;
    if (!vh::paint::nearest(slot, rgb, &p, colour, distance)) return FALSE;
    if (part) *part = p;
    return addVehiclePart(vehicle, p);
}
