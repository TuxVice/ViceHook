#include "game/patterns.h"

#include "support/check.h"

#include <cstring>
#include <vector>

int main() {
    using namespace vh::patterns;

    size_t fixed = 0;
    const auto p = parse("48 8B 05 ? ? ?? 00 C3", &fixed);
    CHECK(p.has_value() && p->size() == 8 && fixed == 5);
    CHECK(p && (*p)[0] == 0x48 && (*p)[3] == -1 && (*p)[5] == -1 && (*p)[7] == 0xC3);
    CHECK(!parse("48 8G"));
    CHECK(!parse("488B"));
    CHECK(!parse(""));
    CHECK(!parse("4"));

    // every match, in order, with wildcards matching anything
    const std::vector<uint8_t> code = {0x90, 0x48, 0x8B, 0x05, 1, 2, 3, 4, 0xC3, 0x48, 0x8B, 0x05, 9, 9, 9, 9, 0xC3, 0x48};
    const auto pat = parse("48 8B 05 ? ? ? ? C3");
    const auto m = find(code.data(), code.size(), *pat, 16);
    CHECK(m.size() == 2 && m[0] == 1 && m[1] == 9);
    CHECK(find(code.data(), code.size(), *pat, 1).size() == 1);
    // a match cut off by the end isn't one: C3 48 8B at 8 is, C3 48 at 16 isn't
    const auto cut = find(code.data(), code.size(), *parse("C3 48 8B"), 16);
    CHECK(cut.size() == 1 && cut[0] == 8);
    // the anchor in the middle: the bytes before it still count
    CHECK(find(code.data(), code.size(), *parse("? 48 8B 05 01"), 16).size() == 1);

    // rip-relative: the target counts from the end of the disp32 and any immediate after it
    CHECK(ripTarget(0x1000, 0x10, 3, 0) == 0x1000 + 3 + 4 + 0x10);
    CHECK(ripTarget(0x1000, -0x20, 2, 1) == 0x1000 + 2 + 4 + 1 - 0x20);

    // a PE32+ image's sections
    std::vector<uint8_t> pe(1024, 0);
    pe[0] = 'M', pe[1] = 'Z';
    const uint32_t nt = 0x80;
    std::memcpy(&pe[0x3C], &nt, 4);
    std::memcpy(&pe[nt], "PE\0\0", 4);
    const uint16_t count = 2, optional = 0xF0, magic = 0x20B;
    const uint32_t stamp = 1794606036;
    std::memcpy(&pe[nt + 4 + 2], &count, 2);
    std::memcpy(&pe[nt + 4 + 4], &stamp, 4);
    std::memcpy(&pe[nt + 4 + 16], &optional, 2);
    std::memcpy(&pe[nt + 4 + 20], &magic, 2);
    const size_t first = nt + 4 + 20 + optional;
    auto section = [&](size_t at, const char* name, uint32_t rva, uint32_t size, uint32_t flags) {
        std::memcpy(&pe[at], name, std::strlen(name));
        std::memcpy(&pe[at + 8], &size, 4);
        std::memcpy(&pe[at + 12], &rva, 4);
        std::memcpy(&pe[at + 36], &flags, 4);
    };
    section(first, ".text", 0x1000, 0x5000, 0x60000020);
    section(first + 40, ".data", 0x6000, 0x800, 0xC0000040);
    uint32_t ts = 0;
    const auto secs = peSections(pe.data(), pe.size(), &ts);
    CHECK(secs.size() == 2);
    CHECK(ts == stamp);
    CHECK(secs.size() == 2 && secs[0].code && !secs[1].code && secs[0].rva == 0x1000 && secs[0].size == 0x5000);
    CHECK(std::strcmp(secs[0].name, ".text") == 0);

    // its data directories: the function table is the fourth
    uint32_t rva = 0, size = 0;
    CHECK(!peDirectory(pe.data(), pe.size(), kPeExceptions, &rva, &size));  // no directories counted yet
    const uint32_t dirs = 16, pdata = 0x6000, pdataSize = 0x180;
    std::memcpy(&pe[nt + 4 + 20 + 108], &dirs, 4);
    std::memcpy(&pe[nt + 4 + 20 + 112 + 3 * 8], &pdata, 4);
    std::memcpy(&pe[nt + 4 + 20 + 112 + 3 * 8 + 4], &pdataSize, 4);
    CHECK(peDirectory(pe.data(), pe.size(), kPeExceptions, &rva, &size) && rva == pdata && size == pdataSize);
    CHECK(!peDirectory(pe.data(), pe.size(), 0, &rva, &size) && rva == 0);  // the export directory is empty
    CHECK(!peDirectory(pe.data(), pe.size(), 16, &rva, &size));
    CHECK(!peDirectory(pe.data(), 0x100, kPeExceptions, &rva, &size));  // cut off before the directories

    pe[0] = 'X';
    CHECK(peSections(pe.data(), pe.size()).empty());
    CHECK(!peDirectory(pe.data(), pe.size(), kPeExceptions, &rva, &size));
    RESULT();
}
