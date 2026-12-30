#include "game/patterns.h"

#include <algorithm>
#include <cstring>
#include <functional>

namespace vh::patterns {

namespace {

int hexDigit(char c) {
    if (c >= '0' && c <= '9') return c - '0';
    if (c >= 'a' && c <= 'f') return c - 'a' + 10;
    if (c >= 'A' && c <= 'F') return c - 'A' + 10;
    return -1;
}

template <typename T>
T at(const uint8_t* p) {
    T v;
    std::memcpy(&v, p, sizeof(T));
    return v;
}

}  // namespace

std::optional<Pattern> parse(std::string_view text, size_t* fixed) {
    Pattern out;
    size_t n = 0;
    for (size_t i = 0; i < text.size();) {
        if (text[i] == ' ') {
            i++;
            continue;
        }
        if (text[i] == '?') {
            out.push_back(-1);
            i += i + 1 < text.size() && text[i + 1] == '?' ? 2 : 1;
        } else {
            if (i + 1 >= text.size()) return std::nullopt;
            const int hi = hexDigit(text[i]), lo = hexDigit(text[i + 1]);
            if (hi < 0 || lo < 0) return std::nullopt;
            out.push_back(hi * 16 + lo);
            n++;
            i += 2;
        }
        // bytes are apart: "4 8" or "488B" are not a pattern
        if (i < text.size() && text[i] != ' ') return std::nullopt;
    }
    if (fixed) *fixed = n;
    if (out.empty()) return std::nullopt;
    return out;
}

std::vector<size_t> find(const uint8_t* data, size_t len, const Pattern& pattern, size_t max) {
    std::vector<size_t> out;
    if (!data || pattern.empty() || len < pattern.size() || !max) return out;
    // the longest run of fixed bytes is searched for, the rest compared around it
    size_t best = 0, bestLen = 0;
    for (size_t i = 0; i < pattern.size();) {
        size_t j = i;
        while (j < pattern.size() && pattern[j] >= 0) j++;
        if (j - i > bestLen) best = i, bestLen = j - i;
        i = j == i ? i + 1 : j;
    }
    if (!bestLen) return out;
    std::vector<uint8_t> anchor;
    for (size_t i = best; i < best + bestLen; i++) anchor.push_back(static_cast<uint8_t>(pattern[i]));
    const std::boyer_moore_horspool_searcher search(anchor.begin(), anchor.end());
    const uint8_t* const end = data + len;
    for (const uint8_t* p = data; (p = std::search(p, end, search)) != end; p++) {
        if (static_cast<size_t>(p - data) < best) continue;
        const uint8_t* m = p - best;
        if (static_cast<size_t>(end - m) < pattern.size()) continue;
        size_t k = 0;
        while (k < pattern.size() && (pattern[k] < 0 || m[k] == pattern[k])) k++;
        if (k == pattern.size()) out.push_back(static_cast<size_t>(m - data));
        if (out.size() == max) break;
    }
    return out;
}

std::vector<Section> peSections(const uint8_t* headers, size_t len, uint32_t* timestamp) {
    std::vector<Section> out;
    if (!headers || len < 0x40 || headers[0] != 'M' || headers[1] != 'Z') return out;
    const uint32_t nt = at<uint32_t>(headers + 0x3C);
    if (nt > len - 0x18 || std::memcmp(headers + nt, "PE\0\0", 4) != 0) return out;
    const uint8_t* file = headers + nt + 4;
    const uint16_t count = at<uint16_t>(file + 2);
    const uint16_t optionalSize = at<uint16_t>(file + 16);
    if (nt + 4 + 20 + 2 > len || at<uint16_t>(file + 20) != 0x20B) return out;  // PE32+ only
    if (timestamp) *timestamp = at<uint32_t>(file + 4);
    const size_t first = nt + 4 + 20 + optionalSize;
    for (uint16_t i = 0; i < count; i++) {
        const size_t s = first + i * 40u;
        if (s + 40 > len) break;
        Section sec{};
        std::memcpy(sec.name, headers + s, 8);
        sec.size = at<uint32_t>(headers + s + 8);
        sec.rva = at<uint32_t>(headers + s + 12);
        sec.code = (at<uint32_t>(headers + s + 36) & 0x20000000u) != 0;
        out.push_back(sec);
    }
    return out;
}

bool peDirectory(const uint8_t* headers, size_t len, int index, uint32_t* rva, uint32_t* size) {
    *rva = *size = 0;
    if (!headers || len < 0x40 || headers[0] != 'M' || headers[1] != 'Z' || index < 0) return false;
    const uint32_t nt = at<uint32_t>(headers + 0x3C);
    if (nt > len - 0x18 || std::memcmp(headers + nt, "PE\0\0", 4) != 0) return false;
    const size_t opt = nt + 4 + 20;
    if (opt + 112 > len || at<uint16_t>(headers + opt) != 0x20B) return false;  // PE32+ only
    if (static_cast<uint32_t>(index) >= at<uint32_t>(headers + opt + 108)) return false;  // NumberOfRvaAndSizes
    const size_t dir = opt + 112 + static_cast<size_t>(index) * 8;
    if (dir + 8 > len) return false;
    *rva = at<uint32_t>(headers + dir), *size = at<uint32_t>(headers + dir + 4);
    return *rva && *size;
}

}  // namespace vh::patterns
