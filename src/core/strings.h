// Text helpers that need no game and no host.
#pragma once
#include <cstdint>
#include <string>
#include <string_view>
#include <vector>

namespace vh {

/**
 * copy UTF-8 into a caller's buffer, cut at a whole character, with its 0
 *
 * @param out the buffer, may be null
 * @param cap its size in bytes
 * @param s the text
 *
 * @returns {int} the whole text's length
 */
int copyUtf8(char* out, int cap, std::string_view s);

/** the text is UTF-8 with no 0 in it */
bool validUtf8(std::string_view s);

/**
 * the code points of UTF-8 text, a broken byte as U+FFFD
 *
 * @param s the text
 *
 * @returns {std::vector<uint32_t>} its code points
 */
std::vector<uint32_t> codepoints(std::string_view s);

/** a code point as UTF-8 */
std::string utf8Of(uint32_t cp);

/** ASCII lower case */
std::string lower(std::string_view s);

/** the two are the same, ASCII case ignored */
bool iequals(std::string_view a, std::string_view b);

/** without spaces and tabs at either end */
std::string_view trim(std::string_view s);

/** a wide (4-byte wchar_t) string as UTF-8, for the exports that take one */
std::string fromWide(const wchar_t* w);

/** the game's 32-bit name hash (joaat) of the lower-cased text */
uint32_t joaat(std::string_view s);

}  // namespace vh
