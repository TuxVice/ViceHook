#include "core/strings.h"

#include "support/check.h"

#include <cstring>

int main() {
    // a cut lands on a whole character, and the whole length comes back
    char out[5];
    CHECK(vh::copyUtf8(out, sizeof(out), "abc") == 3 && std::strcmp(out, "abc") == 0);
    CHECK(vh::copyUtf8(out, sizeof(out), "abcdef") == 6 && std::strcmp(out, "abcd") == 0);
    CHECK(vh::copyUtf8(out, sizeof(out), "ab\xC3\xA9\xC3\xA9") == 6 && std::strcmp(out, "ab\xC3\xA9") == 0);
    CHECK(vh::copyUtf8(out, 4, "ab\xC3\xA9") == 4 && std::strcmp(out, "ab") == 0);
    CHECK(vh::copyUtf8(nullptr, 0, "abc") == 3);

    CHECK(vh::validUtf8("plain \xC3\xA9"));
    CHECK(!vh::validUtf8("\xC3"));
    CHECK(!vh::validUtf8("\xFF"));

    const auto cps = vh::codepoints("a\xC3\xA9\xE2\x82\xAC");
    CHECK(cps.size() == 3 && cps[0] == 'a' && cps[1] == 0xE9 && cps[2] == 0x20AC);
    CHECK(vh::utf8Of(0x20AC) == "\xE2\x82\xAC");

    CHECK(vh::lower("AbC") == "abc");
    CHECK(vh::iequals("Insert", "INSERT"));
    CHECK(!vh::iequals("Insert", "Inser"));
    CHECK(vh::trim("  x y \t") == "x y");

    // joaat as the game hashes names
    CHECK(vh::joaat("") == 0);
    CHECK(vh::joaat("a") == 0xCA2E9442u);
    RESULT();
}
