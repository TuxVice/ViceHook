// Spawning objects, vehicles and peds, giving weapons, and the entity pools (docs/SPAWNING.md), as upstream's
// spawn.cpp. GTA VI creates entities through async natives that return a task. Each call needs the token that the
// calling script program uses for the game's own create task type, and the task must be held strongly until it
// finishes, or the script runtime reclaims it. The engine's pin and unpin helpers are found by pattern; without them
// spawning is off. The game's TLS block, which upstream searched gs:[0x58] for, is PengVIn's title_tls_block.
#include "core/vicehook.h"
#include "game/engine.h"
#include "host/host.h"

#include <algorithm>
#include <cmath>
#include <cstring>
#include <string>
#include <vector>

namespace {

// task types, as the record hash at +0x10 (the same in every program; the token differs per program)
constexpr uint64_t kObjectTask = 0x5A67CA801EB43EC7ull, kVehicleTask = 0xB160382E3F59FF92ull,
                   kPedTask = 0x50C400F33D4A0D55ull, kGiveTask = 0x8DD851918FCDCCA4ull;
constexpr uint64_t kCreateObject = 0xB5D931480F975EE7ull, kCreateVehicle = 0xE964952958DEF7B3ull,
                   kCreatePed = 0x84FAC91ED5FE7B56ull, kSetEntityVisible = 0x37B27ED0E86B4B03ull,
                   kGiveItem = 0xF6B90B9A3B4F8493ull;  // VI_GIVE_ITEM_TO_PED_ASYNC
constexpr int kMaxFrames = 300;

bool rd(uint64_t p, void* out, size_t n) { return vh::host::read(static_cast<uintptr_t>(p), out, n); }

bool inGame(uint64_t p) {
    const uintptr_t base = vh::host::gameBase();
    return base && p >= base && p < base + vh::host::gameSize();
}

/** the script program the task builder would use: the script context at block +0x1478, its fn[4] */
uint64_t scriptProgram() {
    const uint64_t blk = vh::host::tlsBlock();
    uint64_t ctx = 0, vt = 0, f4 = 0;
    if (!blk || !rd(blk + 0x1478, &ctx, 8) || !ctx || !rd(ctx, &vt, 8) || !inGame(vt) || !rd(vt + 0x20, &f4, 8) || !inGame(f4))
        return 0;
    uint64_t prog = 0;
    if (!vh::host::gameCall(static_cast<uintptr_t>(f4), &prog, ctx)) return 0;
    uint32_t count = 0;
    uint64_t tab = 0;
    if (!prog || !rd(prog + 0x144, &count, 4) || count == 0 || !rd(prog + 0x148, &tab, 8) ||
        !vh::host::api->memory.is_readable(static_cast<uintptr_t>(tab), 24))
        return 0;
    return prog;
}

/**
 * this program's token for a task type: its type ranges are 24-byte entries {module, ?, first token, end} at program
 * +0x148 (count at +0x144); a module's 136-byte type records are at [module + 0x30]
 */
uint32_t tokenFor(uint64_t typeHash) {
    static uint64_t cachedProgram, cachedHash;
    static uint32_t cachedToken;
    const uint64_t prog = scriptProgram();
    uint64_t tab = 0;
    if (prog && prog == cachedProgram && typeHash == cachedHash) return cachedToken;
    uint32_t count = 0;
    if (!prog || !rd(prog + 0x148, &tab, 8) || !rd(prog + 0x144, &count, 4)) return 0;
    static std::vector<uint8_t> buf(136 * 4096);
    for (uint32_t i = 0; i < count && i < 64; i++) {
        struct {
            uint64_t mod, x;
            uint32_t base, end;
        } e;
        uint64_t recs = 0;
        if (!rd(tab + i * 24ull, &e, 24) || !rd(e.mod + 0x30, &recs, 8)) continue;
        for (uint32_t first = e.base; first < e.end; first += 4096) {
            const uint32_t n = e.end - first < 4096 ? e.end - first : 4096;
            if (!rd(recs + (first - e.base) * 136ull, buf.data(), n * 136ull)) break;
            for (uint32_t k = 0; k < n; k++) {
                uint64_t hash;
                std::memcpy(&hash, buf.data() + k * 136 + 0x10, 8);
                if (hash == typeHash) {
                    cachedProgram = prog, cachedHash = typeHash, cachedToken = first + k;
                    return cachedToken;
                }
            }
        }
    }
    return 0;
}

/** where a strong handle points now (the GC moves objects): [block + 0x1470] -> [+0x1610] + slot * [+0x161C] */
uint64_t resolveStrong(uint32_t handle) {
    const uint64_t blk = vh::host::tlsBlock();
    uint64_t ctx = 0, slots = 0, v = 0;
    uint32_t stride = 0;
    if (!blk || !rd(blk + 0x1470, &ctx, 8) || !ctx || !rd(ctx + 0x1610, &slots, 8) || !rd(ctx + 0x161C, &stride, 4)) return 0;
    if (!rd(slots + ((handle >> 4) & 0xFFFFFF) * static_cast<uint64_t>(stride), &v, 8)) return 0;
    return v & 0x00FFFFFFFFFFFFFFull;
}

/**
 * pin the task a create (or give) native returned, wait for it, and take the entity out of it; task layout: status
 * byte +0x12 (3 running, 5 done), +0x20 error (0 when none), +0x28 the 16-byte entity reference
 */
BOOL finish(uint64_t task, Entity* out, const char* what) {
    if (out) *out = Entity{};
    alignas(16) uint64_t holder[4] = {};
    if (!vh::host::api->memory.is_readable(static_cast<uintptr_t>(task), 0x40) ||
        !vh::host::gameCallVoid(pattern(P_PIN), holder, task) || !static_cast<uint32_t>(holder[0])) {
        vhLog("%s: the create native gave no task it could hold", what);
        return FALSE;
    }
    uint64_t q[8] = {};
    for (int frame = 0; frame < kMaxFrames; frame++) {
        const uint64_t at = resolveStrong(static_cast<uint32_t>(holder[0]));
        if (at && rd(at, q, sizeof(q)) && ((q[2] >> 16) & 0xFF) == 5) {
            vh::host::gameCallVoid(pattern(P_UNPIN), holder);  // released only once done: an early release corrupted the heap
            if (q[4]) {
                vhLog("%s: the game refused it (error object at +0x20)", what);
                return FALSE;
            }
            if (!out) return TRUE;
            std::memcpy(static_cast<void*>(out), &q[5], sizeof(Entity));
            return out->valid();
        }
        scriptWaitHeld();
    }
    // a task still running after kMaxFrames stays pinned for good (a small leak), as releasing a running one corrupts the heap
    vhLog("%s: not done after %d frames", what, kMaxFrames);
    return FALSE;
}

// what a script owns: the game stops a script's spawns at what it owns as mission entities (98 vehicles and 120 peds
// on build 1.0.2.1), not at the pool's size
constexpr uint64_t kGetEntityScript = 0x5B4D4934A2E49B9Eull, kIsMissionEntity = 0xB24B442EEC7E6F09ull,
                   kThisThreadId = 0x9410969FAAADA3CBull, kHashOfThread = 0xCA4D7C2F8DB34762ull;
constexpr int kScriptLimit[3] = {120, 98, 0};  // peds, vehicles, objects (none seen)

std::vector<VhScriptSpawns> scriptTally(int onlyKind = -1) {
    std::vector<VhScriptSpawns> out;
    nativeInit(0x6471F11FF69D8A77ull);  // PLAYER_PED_ID
    const uint64_t* pr = nativeCall();
    const Entity player{pr[0], pr[1]};
    for (int kind = VH_WORLD_PEDS; kind <= VH_WORLD_OBJECTS; kind++) {
        if (onlyKind >= 0 && kind != onlyKind) continue;
        const int n = worldGetAll(kind, nullptr, 0);
        if (n <= 0) continue;
        std::vector<Entity> ents(static_cast<size_t>(n) + 32);
        const int got = std::min<int>(worldGetAll(kind, ents.data(), static_cast<int>(ents.size())), static_cast<int>(ents.size()));
        for (int i = 0; i < got; i++) {
            // the player's own ped is left out: it reads as owned by the plugins' thread after a run's spawns
            if (kind == VH_WORLD_PEDS && ents[i].a == player.a && ents[i].b == player.b) continue;
            nativeInit(kIsMissionEntity), nativePush64(ents[i].a), nativePush64(ents[i].b);
            if (!(nativeCall()[0] & 0xFF)) continue;
            nativeInit(kGetEntityScript), nativePush64(ents[i].a), nativePush64(ents[i].b);
            const uint32_t thread = static_cast<uint32_t>(nativeCall()[0]);
            if (!thread) continue;
            VhScriptSpawns* s = nullptr;
            for (auto& o : out)
                if (o.thread == thread) s = &o;
            if (!s) {
                nativeInit(kHashOfThread), nativePush64(thread);
                out.push_back(VhScriptSpawns{thread, static_cast<uint32_t>(nativeCall()[0]), 0, 0, 0});
                s = &out.back();
            }
            (kind == VH_WORLD_VEHICLES ? s->vehicles : kind == VH_WORLD_PEDS ? s->peds : s->objects)++;
        }
    }
    return out;
}

/** how many of KIND the calling script thread owns now */
int scriptOwned(int kind) {
    nativeInit(kThisThreadId);
    const uint32_t me = static_cast<uint32_t>(nativeCall()[0]);
    for (const auto& s : scriptTally(kind))
        if (s.thread == me) return kind == VH_WORLD_VEHICLES ? s.vehicles : kind == VH_WORLD_PEDS ? s.peds : s.objects;
    return 0;
}

/** a spawn at the script's limit is refused at once: the game would take the call and let it time out */
bool atScriptLimit(int kind, const char* what) {
    if (kind < 0 || kind > 2 || !kScriptLimit[kind]) return false;
    const int owned = scriptOwned(kind);
    if (owned < kScriptLimit[kind]) return false;
    vhLog("%s: refused: this script already owns %d %s, the most the game lets one script own", what, owned,
          kind == VH_WORLD_VEHICLES ? "vehicles" : "peds");
    return true;
}

bool ready(const char* what) {
    // an unload handler's stand-in script has no fiber: scriptWait returns at once, so the task would be left behind
    if (!scriptCanWait()) return vhLog("%s: refused: it waits for the game, so only a script can call it", what), false;
    if (!knownBuild())
        return vhLog("%s: off: game build %u is not one ViceHook knows", what, getGameVersion()), false;
    const std::string off = patternNeed({P_PIN, P_UNPIN});
    if (!off.empty()) vhLog("%s: spawning is %s", what, off.c_str());
    return off.empty();
}

// ---- the entity pools -------------------------------------------------------------------------------------------

// a pool's header: +0x00 the entities, +0x08 stride, +0x0C capacity, +0x10 used, +0x28 one u32 of flags per slot,
// +0x30 mask; entity +0x30 is its type (2 vehicle, 3 ped, 4 object)
struct PoolHeader {
    uint64_t storage;
    uint32_t stride, capacity, used, reserved;
    uint64_t pages, freeHead, slots;
    uint32_t mask, pad;
};
const char* const kPoolName[] = {"peds", "vehicles", "objects"};
const EnginePattern kPoolPattern[] = {P_PED_POOL, P_VEHICLE_POOL, P_OBJECT_POOL};

bool poolHeader(int kind, PoolHeader* h) {
    if (kind < VH_WORLD_PEDS || kind > VH_WORLD_OBJECTS || !pattern(kPoolPattern[kind])) return false;
    constexpr uint64_t kUserEnd = 1ull << 47;
    uint64_t at = 0;
    return rd(pattern(kPoolPattern[kind]), &at, 8) && at && rd(at, h, sizeof(*h)) && h->storage >= 0x10000 &&
           h->storage < kUserEnd && h->slots >= 0x10000 && h->slots < kUserEnd && h->stride >= 0x40 && h->stride <= 0x4000 &&
           h->capacity && h->capacity <= 65536 && h->mask && h->used <= h->capacity;
}

/** the 16-byte handle natives take; false when it faulted or the entity has none; mode 0 only looks it up */
bool handleOf(uint64_t entity, Entity* out) {
    alignas(16) uint64_t h[2] = {};
    if (!vh::host::gameCallVoid(pattern(P_ENTITY_HANDLE), entity, h, 0)) return false;
    for (uint64_t c : h)
        if (c == 0 || c == ~0ull || static_cast<uint32_t>(c) == 0xFFFFFFFFu || (c >> 32) == 0xFFFFFFFFu) return false;
    out->a = h[0], out->b = h[1];
    return true;
}

/** one pool as it was at one moment: its header and the used slots */
struct PoolView {
    PoolHeader h{};
    std::vector<uint32_t> slots;

    uint64_t entity(uint32_t i) const { return h.storage + static_cast<uint64_t>(i) * h.stride; }
    // peds and objects carry their type at +0x30; vehicles carry several (cars, bikes, boats...): not checked
    bool ofKind(int kind, uint32_t i) const {
        static const uint8_t kType[] = {3, 2, 4};
        uint8_t type = 0;
        return kind == VH_WORLD_VEHICLES || (rd(entity(i) + 0x30, &type, 1) && type == kType[kind]);
    }
    // x and y are a float and a number of 32 m cells
    bool position(uint32_t i, double out[3]) const {
        struct {
            float f[3];
            int16_t cell[2];
        } at;
        static_assert(sizeof(at) == 0x10);
        if (!rd(entity(i) + 0x70, &at, sizeof(at))) return false;
        out[0] = at.f[0] + 32.0 * at.cell[0], out[1] = at.f[1] + 32.0 * at.cell[1], out[2] = at.f[2];
        return true;
    }
};

/** KIND's pool into V; "" when it worked, else why not */
std::string poolView(int kind, PoolView* v) {
    std::string off = patternNeed({kPoolPattern[kind], P_ENTITY_HANDLE});
    if (!off.empty()) return off;
    const std::string pool = std::string("the ") + kPoolName[kind] + " pool";
    if (!poolHeader(kind, &v->h)) return pool + " can't be read";
    std::vector<uint32_t> flags(v->h.capacity);
    if (!rd(v->h.slots, flags.data(), flags.size() * 4)) return pool + "'s slots can't be read";
    v->slots.clear();
    // a full mask is a used slot in all three pools
    for (uint32_t i = 0; i < v->h.capacity; i++)
        if ((flags[i] & v->h.mask) == v->h.mask) v->slots.push_back(i);
    return {};
}

/** do the places read from the pool agree with GET_ENTITY_COORDS: 1 yes, 0 none asked, -1 all asked are over 1 m off */
int poolPlacesAgree(int kind, const PoolView& c) {
    static uint32_t next[3];
    int wrong = 0, asked = 0, lookups = 0;
    for (uint32_t k = 0; k < c.slots.size() && wrong < 8 && asked < 64 && lookups < 256; k++) {
        const uint32_t i = c.slots[next[kind]++ % c.slots.size()];
        double p[3];
        Entity e;
        if (!c.ofKind(kind, i) || !c.position(i, p)) continue;
        lookups++;
        if (!handleOf(c.entity(i), &e)) continue;
        asked++;
        nativeInit(0x6C660BB25792A0F9ull);  // GET_ENTITY_COORDS
        nativePush64(e.a), nativePush64(e.b), nativePush64(1);
        Vector3 at;
        std::memcpy(static_cast<void*>(&at), nativeCall(), 16);
        if (at.x == 0 && at.y == 0 && at.z == 0) continue;
        const double x = p[0] - at.x, y = p[1] - at.y, z = p[2] - at.z;
        if (x * x + y * y + z * z <= 1) return 1;
        wrong++;
    }
    return wrong ? -1 : 0;
}

}  // namespace

VH_API BOOL spawnObject(uint64_t modelKey, Vector3 pos, Object* out) {
    const char* what = "spawnObject";
    if (!out || !finiteFor(what, {pos.x, pos.y, pos.z}) || !ready(what)) return FALSE;
    const uint32_t token = tokenFor(kObjectTask);
    if (!token) return vhLog("%s: no object task type in this script program", what), FALSE;
    // the game's own calls: model, position, false, true, (unread), false, false, 0, cancel token, type token
    uint64_t cells[11] = {modelKey, 0, 0, 0, 1, 0, 0, 0, 0, 0, token};
    std::memcpy(&cells[1], &pos, 16);
    nativeInit(kCreateObject);
    for (uint64_t c : cells) nativePush64(c);
    return finish(nativeCall()[0], out, what);
}

VH_API BOOL spawnPed(uint64_t modelKey, Vector3 pos, float heading, Ped* out) {
    const char* what = "spawnPed";
    if (!out || !finiteFor(what, {pos.x, pos.y, pos.z, heading}) || !ready(what) || atScriptLimit(VH_WORLD_PEDS, what)) return FALSE;
    const uint32_t token = tokenFor(kPedTask);
    if (!token) return vhLog("%s: no ped task type in this script program", what), FALSE;
    // model, position, heading, true, false, true, (unread), a per-call u64, -15793149, true, two cells, type token
    uint64_t cells[14] = {modelKey, 0, 0, 0, 1, 0, 1, 0, 0, static_cast<uint32_t>(-15793149), 1, 0, 0, token};
    std::memcpy(&cells[1], &pos, 16);
    std::memcpy(&cells[3], &heading, 4);
    nativeInit(kCreatePed);
    for (uint64_t c : cells) nativePush64(c);
    if (!finish(nativeCall()[0], out, what)) return FALSE;
    // a ped made with these cells is hidden until made visible
    nativeInit(kSetEntityVisible);
    for (uint64_t c : {out->a, out->b, uint64_t{1}}) nativePush64(c);
    nativeCall();
    return TRUE;
}

VH_API BOOL spawnVehicle(uint64_t modelKey, Vector3 pos, float heading, Vehicle* out) {
    const char* what = "spawnVehicle";
    if (!out || !finiteFor(what, {pos.x, pos.y, pos.z, heading}) || !ready(what) || atScriptLimit(VH_WORLD_VEHICLES, what))
        return FALSE;
    const uint32_t token = tokenFor(kVehicleTask);
    if (!token) return vhLog("%s: no vehicle task type in this script program", what), FALSE;
    // the 96-byte block as the game's own calls fill it: model at +0x00, -1 at +0x1C, position at +0x20, heading at
    // +0x30, flags 0x10100 at +0x38, -1.0f at +0x54; then the cancel token (0) and the type token
    uint64_t cells[14] = {modelKey, 0, 0, 0xFFFFFFFF00000000ull};
    std::memcpy(&cells[4], &pos, 12);
    std::memcpy(&cells[6], &heading, 4);
    cells[7] = 0x10100, cells[10] = 0xBF80000000000000ull, cells[13] = token;
    nativeInit(kCreateVehicle);
    for (uint64_t c : cells) nativePush64(c);
    return finish(nativeCall()[0], out, what);
}

// one weapon as the game's own cheats give it: VI_GIVE_ITEM_TO_PED_ASYNC with the ped, a 48-byte request (+0x10 the
// weapon key, +0x18 mode 2, +0x1C -1, +0x24 the reason joaat("Default")), a cancel token and the give task's token.
// TRUE only when the ped has the weapon after the give
VH_API BOOL giveWeapon(Ped ped, uint32_t weaponKey) {
    const char* what = "giveWeapon";
    if (!weaponKey || !ready(what)) return FALSE;
    const uint32_t token = tokenFor(kGiveTask);
    if (!token) return vhLog("%s: no give task type in this script program", what), FALSE;
    uint32_t req[12] = {};
    req[4] = weaponKey, req[6] = 2, req[7] = 0xFFFFFFFF, req[9] = 0xE4DF46D5;
    uint64_t cells[10] = {};
    std::memcpy(&cells[0], &ped, sizeof(Entity));
    std::memcpy(&cells[2], req, sizeof(req));
    cells[9] = token;
    nativeInit(kGiveItem);
    for (uint64_t c : cells) nativePush64(c);
    if (!finish(nativeCall()[0], nullptr, what)) return FALSE;
    nativeInit(0x770BD74372134FD0ull);  // HAS_PED_GOT_WEAPON
    nativePush64(ped.a), nativePush64(ped.b), nativePush64(weaponKey), nativePush64(0), nativePush64(0);
    if (nativeCall()[0] & 0xFF) return vhLog("%s: gave 0x%08X", what, weaponKey), TRUE;
    vhLog("%s: the game finished the give of 0x%08X but the ped hasn't got it", what, weaponKey);
    return FALSE;
}

VH_API int worldGetAll(int kind, Entity* out, int cap) {
    const char* what = "worldGetAll";
    if (kind == VH_WORLD_PICKUPS) {
        vhLogOnce("world pickups", "%s: pickups are not in the Linux port yet", what);
        return -1;
    }
    if (kind < VH_WORLD_PEDS || kind > VH_WORLD_OBJECTS || cap < 0 || (cap && !out)) return -1;
    PoolView c;
    const std::string why = poolView(kind, &c);
    if (!why.empty()) return vhLogOnce(std::string("world ") + kPoolName[kind], "%s: %s", what, why.c_str()), -1;
    int n = 0;
    for (uint32_t i : c.slots) {
        Entity ent;
        if (!c.ofKind(kind, i) || !handleOf(c.entity(i), &ent)) continue;
        if (n < cap) out[n] = ent;
        n++;
    }
    return n;
}

VH_API int worldGetNear(int kind, const Vector3* pos, float radius, Entity* out, int cap) {
    const char* what = "worldGetNear";
    if (kind < VH_WORLD_PEDS || kind > VH_WORLD_OBJECTS || cap < 0 || (cap && !out) || !pos || !std::isfinite(pos->x) ||
        !std::isfinite(pos->y) || !std::isfinite(pos->z) || !std::isfinite(radius) || !(radius > 0) ||
        !vh::host::onScriptThread())
        return -1;
    static bool agreed[3], checking;
    static std::string said[3];  // mods call this every frame: a reason is logged once
    if (checking) return -1;     // a plugin's watcher on GET_ENTITY_COORDS called this from inside the check below
    PoolView c;
    std::string why = poolView(kind, &c);
    if (why.empty() && !agreed[kind]) {
        checking = true;
        const int r = poolPlacesAgree(kind, c);
        checking = false;
        if (r > 0) agreed[kind] = true;
        if (r < 0) why = std::string("the places read from the ") + kPoolName[kind] + " pool don't agree with GET_ENTITY_COORDS";
    }
    if (!why.empty()) {
        if (said[kind] != why) said[kind] = why, vhLog("%s: %s", what, why.c_str());
        return -1;
    }
    struct Hit {
        double d2;
        uint32_t slot;
        Entity e;
    };
    std::vector<Hit> hits;
    const double r2 = static_cast<double>(radius) * radius;
    for (uint32_t i : c.slots) {
        double p[3];
        if (!c.ofKind(kind, i) || !c.position(i, p)) continue;
        const double x = p[0] - pos->x, y = p[1] - pos->y, z = p[2] - pos->z, d2 = x * x + y * y + z * z;
        Hit hit{d2, i, {}};
        if (!(d2 <= r2) || !handleOf(c.entity(i), &hit.e)) continue;
        hits.push_back(hit);
    }
    std::sort(hits.begin(), hits.end(), [](const Hit& a, const Hit& b) { return a.d2 != b.d2 ? a.d2 < b.d2 : a.slot < b.slot; });
    for (size_t i = 0; i < hits.size() && i < static_cast<size_t>(cap); i++) out[i] = hits[i].e;
    return static_cast<int>(hits.size());
}

VH_API BOOL poolCapacity(int kind, int* used, int* max) {
    PoolHeader h{};
    if (!poolHeader(kind, &h)) return FALSE;
    if (used) *used = static_cast<int>(h.used);
    if (max) *max = static_cast<int>(h.capacity);
    return TRUE;
}

VH_API BOOL scriptSpawnCount(int kind, int* count, int* limit) {
    if (kind < VH_WORLD_PEDS || kind > VH_WORLD_OBJECTS || !scriptCanWait()) return FALSE;
    if (count) *count = scriptOwned(kind);
    if (limit) *limit = kScriptLimit[kind];
    return TRUE;
}

VH_API int scriptSpawnCounts(VhScriptSpawns* out, int cap) {
    if (!scriptCanWait() || (cap > 0 && !out)) return -1;
    const std::vector<VhScriptSpawns> all = scriptTally();
    for (int i = 0; i < cap && i < static_cast<int>(all.size()); i++) out[i] = all[i];
    return static_cast<int>(all.size());
}
