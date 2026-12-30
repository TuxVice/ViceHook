// game/handlers.h: the handler scan and the vehicle parts decode over images made here, and over the game's own exe
// when VICEHOOK_GAME_EXE names it (skipped without)
#include "game/handlers.h"

#include "support/check.h"

#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <vector>

using namespace vh::handlers;

namespace {

constexpr uint32_t kT0 = 0x1000, kT1 = 0x3000, kPdata = 0x3000;

/** an image with a code section at kT0 and a function table at kPdata */
struct Fake {
    std::vector<uint8_t> bytes = std::vector<uint8_t>(0x4000, 0xCC);
    uint32_t functions = 0;

    Image image() const { return {bytes.data(), bytes.size()}; }

    void put(uint32_t at, std::initializer_list<uint8_t> b) {
        for (uint8_t x : b) bytes[at++] = x;
    }

    void put64(uint32_t at, uint64_t v) { std::memcpy(&bytes[at], &v, 8); }

    /** a function table row */
    void function(uint32_t begin, uint32_t end) {
        const uint32_t row[3] = {begin, end, 0};
        std::memcpy(&bytes[kPdata + functions++ * 12], row, 12);
    }

    /** a handler at BEGIN: the argument count check, a js rel8 to a mov r64, imm64 of ID */
    void handler(uint32_t begin, uint64_t id) {
        put(begin, {0x48, 0x83, 0xEC, 0x28, 0x83, 0x79, 0x10, 0x00, 0x78, 0x20});  // sub rsp; cmp [rcx+0x10], 0; js +0x20
        put(begin + 0x2A, {0x48, 0xB9});                                             // mov rcx, id
        put64(begin + 0x2C, id);
        function(begin, begin + 0x40);
    }

    uint32_t tableSize() const { return functions * 12; }
};

}  // namespace

int main() {
    // the scan: handlers named by their failure path, with js rel8 or rel32
    {
        Fake f;
        f.handler(0x1100, 0x1111222233334444ull);
        f.put(0x1200, {0x83, 0x79, 0x10, 0x00, 0x0F, 0x88, 0x30, 0x00, 0x00, 0x00});  // js rel32 to 0x123A
        f.put(0x123A, {0x90, 0x49, 0xB8});                                             // nop; mov r8, id
        f.put64(0x123D, 0x5555666677778888ull);
        f.function(0x1200, 0x1260);
        f.function(0x1300, 0x1340);  // a function that is no handler
        f.function(0x2FF8, 0x3010);  // past the code section
        f.function(0x1400, 0x1408);  // too short to be one
        const auto h = scan(f.image(), kPdata, f.tableSize(), kT0, kT1);
        CHECK(h.size() == 2);
        CHECK(h.count(0x1111222233334444ull) && h.at(0x1111222233334444ull) == 0x1100);
        CHECK(h.count(0x5555666677778888ull) && h.at(0x5555666677778888ull) == 0x1200);
        CHECK(handlerId(f.image(), 0x1100, 0x1140, kT0, kT1) == 0x1111222233334444ull);
        CHECK(handlerId(f.image(), 0x1300, 0x1340, kT0, kT1) == 0);
    }
    // an id two functions name is never bound
    {
        Fake f;
        f.handler(0x1100, 42);
        f.handler(0x1200, 42);
        f.handler(0x1300, 43);
        const auto h = scan(f.image(), kPdata, f.tableSize(), kT0, kT1);
        CHECK(h.size() == 1 && h.count(43) && !h.count(42));
    }
    // a failure path outside the code, a table or function past the image's end
    {
        Fake f;
        f.put(0x1100, {0x83, 0x79, 0x10, 0x00, 0x0F, 0x88, 0x00, 0x00, 0x00, 0x7F});  // js far away
        CHECK(handlerId(f.image(), 0x1100, 0x1140, kT0, kT1) == 0);
        CHECK(handlerId(f.image(), 0x3FF0, 0x4100, kT0, 0x5000) == 0);
        CHECK(scan(f.image(), 0x3FF8, 0x30, kT0, kT1).empty());
    }
    // the decode says why, and reads nothing past the image's end
    {
        Fake f;
        VehPartsCode d;
        const char* why = "";
        CHECK(!decodeVehParts(f.image(), 0, 0x1200, &d, &why) && std::strcmp(why, "the add-a-part native is not there") == 0);
        f.put(0x1100, {0xE9, 0, 0, 0, 0});
        CHECK(!decodeVehParts(f.image(), 0x1100, 0x1200, &d, &why) && std::strcmp(why, "the add-a-part native is hooked") == 0);
        CHECK(!decodeVehParts(f.image(), 0x1200, 0x1300, &d, &why) && std::strcmp(why, "the add-a-part native's handler has changed") == 0);
        f.put(0x3FF0, {0x48, 0x8D, 0x3D});  // a lea at the very end, its operands cut off
        CHECK(!decodeVehParts(f.image(), 0x3FF0, 0x1300, &d, &why));
        CHECK(!decodeVehParts(f.image(), 0x3FFF, 0x1300, &d, &why));
    }

    // the game's exe, laid out as an image: upstream's addresses for build 1.0.2.1
    if (const char* exe = getenv("VICEHOOK_GAME_EXE"); exe && *exe) {
        std::vector<uint8_t> bytes;
        uint32_t stamp = 0;
        CHECK(layOut(exe, &bytes, &stamp));
        const Image im{bytes.data(), bytes.size()};
        uint32_t t0 = 0, t1 = 0, pdata = 0, pdataSize = 0;
        CHECK(codeAndTable(im, &t0, &t1, &pdata, &pdataSize));
        const auto h = scan(im, pdata, pdataSize, t0, t1);
        printf("exe: timestamp %u, %zu handlers\n", stamp, h.size());
        if (stamp == 1794606036) {
            CHECK(h.size() > 6000);
            CHECK(h.count(kAddPart) && h.at(kAddPart) == 0x4A7E390);
            VehPartsCode d;
            const char* why = "";
            const bool ok = decodeVehParts(im, h.count(kAddPart) ? h.at(kAddPart) : 0, h.count(kRemovePart) ? h.at(kRemovePart) : 0, &d, &why);
            if (!ok) fprintf(stderr, "decode: %s\n", why);
            CHECK(ok);
            CHECK(d.lock == 0xAAD44E0 && d.lockFn == 0x4B40 && d.unlockFn == 0x4D9DAB0);
            CHECK(d.lookup == 0xD35050 && d.comp == 0x4E68150 && d.objId == 0x9C);
            CHECK(d.catalogue == 0xAB83EB8 && d.recordBase == 0xAB83EC0);
            CHECK(d.apply == 0x3D1E560 && d.remove == 0x3D1E200);
            CHECK(d.count == 0x304 && d.list == 0x308 && d.pendingAdd == 0x288 && d.pendingRemove == 0x290);
        }
    } else {
        printf("exe: VICEHOOK_GAME_EXE not set, skipped\n");
    }
    std::vector<uint8_t> none;
    CHECK(!layOut("/nonexistent/game.exe", &none) && none.empty());
    RESULT();
}
