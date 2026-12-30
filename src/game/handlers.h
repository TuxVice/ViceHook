// The game's native handlers, found in its code, and what upstream reads out of them: no game and no host, so the
// tests run it over an image of their own. PengVIn calls natives by id and hands out no handler addresses, so these
// are found as upstream finds them: every function in the exe's function table (.pdata) whose code checks the call's
// argument count and, on failure, names its own 64-bit id.
#pragma once
#include <cstddef>
#include <cstdint>
#include <string>
#include <unordered_map>
#include <vector>

namespace vh::handlers {

/** a game image as the loader lays it out: RVA n at base + n */
struct Image {
    const uint8_t* base = nullptr;
    size_t size = 0;
};

/**
 *
 * a PE32+ exe file laid out as the loader lays out its image: the headers, then each section at its RVA
 *
 * @param path the file
 * @param image the image's bytes
 * @param timestamp the file header's TimeDateStamp, may be null
 *
 * @returns {bool} false when the file can't be read or isn't a PE32+ exe
 */
bool layOut(const std::string& path, std::vector<uint8_t>* image, uint32_t* timestamp = nullptr);

/**
 *
 * the image's code section and function table, from its headers
 *
 * @param image the image
 * @param t0 the code section's first RVA
 * @param t1 the RVA just past the code section
 * @param pdata the function table's RVA
 * @param pdataSize its size in bytes
 *
 * @returns {bool} false when the headers have no .text section or no function table
 */
bool codeAndTable(const Image& image, uint32_t* t0, uint32_t* t1, uint32_t* pdata, uint32_t* pdataSize);

/**
 *
 * the native id a function's code names, as upstream's handlerId: a compare of the argument count (cmp dword
 * [rcx+0x10], 0), a js to the failure path, and the id there as a mov r64, imm64
 *
 * @param image the image
 * @param begin the function's RVA
 * @param end the RVA just past it
 * @param t0 the code section's first RVA
 * @param t1 the RVA just past the code section
 *
 * @returns {uint64_t} the id, 0 when the function is no handler
 */
uint64_t handlerId(const Image& image, uint32_t begin, uint32_t end, uint32_t t0, uint32_t t1);

/**
 *
 * every handler in the function table. an id two functions name is left out: it is never bound
 *
 * @param image the image
 * @param pdata the function table's RVA
 * @param pdataSize its size in bytes
 * @param t0 the code section's first RVA
 * @param t1 the RVA just past the code section
 *
 * @returns {std::unordered_map<uint64_t, uint32_t>} each handler's RVA by native id
 */
std::unordered_map<uint64_t, uint32_t> scan(const Image& image, uint32_t pdata, uint32_t pdataSize, uint32_t t0, uint32_t t1);

/** the add-a-part and remove-a-part natives (_0xF8D9720AB9633C40, _0xBAF45734DD937C4E) */
constexpr uint64_t kAddPart = 0xF8D9720AB9633C40ull, kRemovePart = 0xBAF45734DD937C4Eull;

/** what upstream's vehicle parts read out of the two handlers: RVAs, and offsets in the part component */
struct VehPartsCode {
    uint32_t lock = 0, lockFn = 0, unlockFn = 0;  // the natives' lock and its two functions
    uint32_t lookup = 0;                          // entity to object
    uint32_t objId = 0;                           // offset of the object's component id
    uint32_t comp = 0;                            // component id to part component
    uint32_t catalogue = 0, recordBase = 0;       // globals: the part catalogue, the base its record offsets add to
    uint32_t apply = 0;                           // puts one catalogue record on
    uint32_t remove = 0;                          // takes a part off by id
    uint32_t count = 0, list = 0, pendingAdd = 0, pendingRemove = 0;
};

/**
 *
 * read the vehicle parts' functions and offsets out of the two handlers, as upstream's vehPartsDecode. every read
 * stays inside the image
 *
 * @param image the image
 * @param add the add-a-part handler's RVA, 0 when it wasn't found
 * @param remove the remove-a-part handler's RVA, 0 when it wasn't found
 * @param out what was read
 * @param why why not, when it fails
 *
 * @returns {bool} true when the code is the shape upstream knows
 */
bool decodeVehParts(const Image& image, uint32_t add, uint32_t remove, VehPartsCode* out, const char** why);

}  // namespace vh::handlers
