// Byte patterns ("48 8B 05 ? ? ? ? C3") and the PE headers of the game image, with no game and no host: the search
// itself, which game/engine.cpp runs over the image's code and the tests over buffers of their own.
#pragma once
#include <cstddef>
#include <cstdint>
#include <optional>
#include <string_view>
#include <vector>

namespace vh::patterns {

/** a byte, or -1 for any byte */
using Pattern = std::vector<int>;

/**
 * read a pattern: two hex digits a byte, ? or ?? for any byte, spaces between
 *
 * @param text the pattern
 * @param fixed how many bytes are not wildcards, may be null
 *
 * @returns {std::optional<Pattern>} the pattern, or nothing when it isn't one
 */
std::optional<Pattern> parse(std::string_view text, size_t* fixed = nullptr);

/**
 * every match of a pattern in a buffer
 *
 * @param data the buffer
 * @param len its size
 * @param pattern the pattern, with at least one fixed byte
 * @param max the most matches wanted
 *
 * @returns {std::vector<size_t>} the offsets of the matches, in order
 */
std::vector<size_t> find(const uint8_t* data, size_t len, const Pattern& pattern, size_t max);

/**
 * where a rip-relative disp32 points
 *
 * @param match the match's address
 * @param disp32 the disp32's value
 * @param disp its offset in the match
 * @param tail bytes of the same instruction after it (an immediate)
 *
 * @returns {uintptr_t} the target
 */
inline uintptr_t ripTarget(uintptr_t match, int32_t disp32, int disp, int tail) {
    return match + static_cast<uintptr_t>(disp) + 4 + static_cast<uintptr_t>(tail) + static_cast<intptr_t>(disp32);
}

/** one section of a PE image */
struct Section {
    char name[9];
    uint32_t rva;
    uint32_t size;
    bool code;  // IMAGE_SCN_MEM_EXECUTE
};

/**
 * the sections of a PE image from its first page
 *
 * @param headers the image's first bytes
 * @param len how many there are
 * @param timestamp the file header's TimeDateStamp, may be null
 *
 * @returns {std::vector<Section>} its sections, empty when it isn't a PE32+ image
 */
std::vector<Section> peSections(const uint8_t* headers, size_t len, uint32_t* timestamp = nullptr);

/** the exception directory: the function table, .pdata */
constexpr int kPeExceptions = 3;

/**
 * one of a PE32+ image's data directories, from its first page
 *
 * @param headers the image's first bytes
 * @param len how many there are
 * @param index which directory (kPeExceptions)
 * @param rva where it is
 * @param size how big it is
 *
 * @returns {bool} false when it isn't a PE32+ image or has no such directory
 */
bool peDirectory(const uint8_t* headers, size_t len, int index, uint32_t* rva, uint32_t* size);

}  // namespace vh::patterns
