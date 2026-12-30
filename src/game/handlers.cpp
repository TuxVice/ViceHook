#include "game/handlers.h"

#include "game/patterns.h"

#include <algorithm>
#include <cstdio>
#include <cstring>

namespace vh::handlers {

namespace {

/** reads inside one image: a read past its end gives nothing */
struct Reader {
    const Image& im;

    bool in(uint64_t rva, uint64_t n) const { return rva <= im.size && n <= im.size - rva; }

    template <typename T>
    bool get(uint64_t rva, T* v) const {
        if (!in(rva, sizeof(T))) return false;
        std::memcpy(v, im.base + rva, sizeof(T));
        return true;
    }

    uint8_t byte(uint64_t rva) const {
        uint8_t b = 0;
        get(rva, &b);
        return b;
    }

    /** the bytes at RVA are these */
    bool is(uint64_t rva, const char* bytes, size_t len) const { return in(rva, len) && std::memcmp(im.base + rva, bytes, len) == 0; }

    /** the first RVA in [from, from + n) where the bytes are, 0 for none */
    uint32_t find(uint32_t from, size_t n, const char* bytes, size_t len) const {
        if (!from) return 0;
        for (size_t i = 0; i + len <= n; i++)
            if (is(from + i, bytes, len)) return static_cast<uint32_t>(from + i);
        return 0;
    }

    /** where the rel32 at the end of the LEN byte instruction at RVA points, 0 when outside the image */
    uint32_t rel32(uint32_t rva, int len) const {
        int32_t d = 0;
        if (!rva || !get(rva + len - 4, &d)) return 0;
        const int64_t to = static_cast<int64_t>(rva) + len + d;
        return to > 0 && static_cast<uint64_t>(to) < im.size ? static_cast<uint32_t>(to) : 0;
    }

    uint32_t u32(uint64_t rva) const {
        uint32_t v = 0;
        get(rva, &v);
        return v;
    }
};

#define FIND(from, n, lit) r.find(from, n, lit, sizeof(lit) - 1)
#define IS(at, lit) r.is(at, lit, sizeof(lit) - 1)

}  // namespace

bool layOut(const std::string& path, std::vector<uint8_t>* image, uint32_t* timestamp) {
    image->clear();
    FILE* f = fopen(path.c_str(), "rb");
    if (!f) return false;
    uint8_t headers[4096];
    const size_t got = fread(headers, 1, sizeof(headers), f);
    uint32_t stamp = 0;
    const auto sections = patterns::peSections(headers, got, &stamp);
    uint32_t nt = 0;
    if (got >= 0x40) std::memcpy(&nt, headers + 0x3C, 4);
    const size_t opt = static_cast<size_t>(nt) + 24;
    uint32_t sizeOfImage = 0, sizeOfHeaders = 0;
    if (sections.empty() || opt + 64 > got) return fclose(f), false;
    std::memcpy(&sizeOfImage, headers + opt + 56, 4);
    std::memcpy(&sizeOfHeaders, headers + opt + 60, 4);
    if (!sizeOfImage || sizeOfImage > (1u << 30)) return fclose(f), false;
    try {
        image->assign(sizeOfImage, 0);
    } catch (...) {
        return fclose(f), false;
    }
    std::memcpy(image->data(), headers, std::min<size_t>({got, sizeOfHeaders, sizeOfImage}));
    // the section table again, for each section's place in the file, which peSections doesn't keep
    uint16_t optionalSize = 0;
    std::memcpy(&optionalSize, headers + nt + 20, 2);
    const size_t first = opt + optionalSize;
    bool ok = true;
    for (size_t i = 0; i < sections.size() && ok; i++) {
        const size_t s = first + i * 40;
        if (s + 40 > got) break;
        uint32_t vsize, va, rawSize, raw;
        std::memcpy(&vsize, headers + s + 8, 4), std::memcpy(&va, headers + s + 12, 4);
        std::memcpy(&rawSize, headers + s + 16, 4), std::memcpy(&raw, headers + s + 20, 4);
        const uint64_t n = std::min(rawSize, vsize ? vsize : rawSize);
        if (!n) continue;
        if (va + n > sizeOfImage) {
            ok = false;
            break;
        }
        ok = fseek(f, static_cast<long>(raw), SEEK_SET) == 0 && fread(image->data() + va, 1, n, f) == n;
    }
    fclose(f);
    if (!ok) image->clear();
    else if (timestamp) *timestamp = stamp;
    return ok;
}

bool codeAndTable(const Image& image, uint32_t* t0, uint32_t* t1, uint32_t* pdata, uint32_t* pdataSize) {
    *t0 = *t1 = 0;
    const size_t len = image.size < 4096 ? image.size : 4096;
    for (const auto& s : patterns::peSections(image.base, len))
        if (s.code && std::strcmp(s.name, ".text") == 0) *t0 = s.rva, *t1 = s.rva + s.size;
    return *t1 > *t0 && *t1 <= image.size && patterns::peDirectory(image.base, len, patterns::kPeExceptions, pdata, pdataSize) &&
           *pdata + static_cast<uint64_t>(*pdataSize) <= image.size;
}

uint64_t handlerId(const Image& image, uint32_t begin, uint32_t end, uint32_t t0, uint32_t t1) {
    const Reader r{image};
    if (end <= begin || !r.in(begin, end - begin)) return 0;
    const uint32_t size = end - begin, len = size < 0x50 ? size : 0x50;
    const uint8_t* f = image.base + begin;
    for (uint32_t o = 0; o + 4 <= len; o++) {
        if (f[o] != 0x83 || f[o + 1] != 0x79 || f[o + 2] != 0x10 || f[o + 3] != 0x00) continue;  // cmp dword [rcx+0x10], 0
        int64_t tgt = -1;
        for (uint32_t k = o + 4; k < o + 16 && k + 6 <= size; k++) {
            if (f[k] == 0x78) {  // js rel8
                tgt = static_cast<int64_t>(begin) + k + 2 + static_cast<int8_t>(f[k + 1]);
                break;
            }
            if (f[k] == 0x0F && f[k + 1] == 0x88) {  // js rel32
                int32_t d;
                std::memcpy(&d, f + k + 2, 4);
                tgt = static_cast<int64_t>(begin) + k + 6 + d;
                break;
            }
        }
        if (tgt < t0 || tgt + 24 > t1 || !r.in(static_cast<uint64_t>(tgt), 24)) return 0;
        const uint8_t* t = image.base + tgt;
        for (int k = 0; k < 14; k++)
            if ((t[k] == 0x48 || t[k] == 0x49) && t[k + 1] >= 0xB8 && t[k + 1] <= 0xBF) {  // mov r64, imm64
                uint64_t id;
                std::memcpy(&id, t + k + 2, 8);
                return id;
            }
        return 0;
    }
    return 0;
}

std::unordered_map<uint64_t, uint32_t> scan(const Image& image, uint32_t pdata, uint32_t pdataSize, uint32_t t0, uint32_t t1) {
    std::unordered_map<uint64_t, uint32_t> out;
    std::unordered_map<uint64_t, int> seen;
    const Reader r{image};
    if (!r.in(pdata, pdataSize)) return out;
    for (uint32_t i = 0; i + 12 <= pdataSize; i += 12) {  // RUNTIME_FUNCTION: begin, end, unwind info
        const uint32_t begin = r.u32(pdata + i), end = r.u32(pdata + i + 4);
        if (begin < t0 || end > t1 || end < begin + 0x10) continue;
        const uint64_t id = handlerId(image, begin, end, t0, t1);
        if (!id) continue;
        if (++seen[id] == 1) out[id] = begin;
        else out.erase(id);  // ambiguous: never bound
    }
    return out;
}

bool decodeVehParts(const Image& image, uint32_t h, uint32_t rh, VehPartsCode* d, const char** why) {
    const Reader r{image};
    *d = {};
    *why = "the add-a-part native is not there";
    if (!h) return false;
    *why = "the add-a-part native is hooked";
    if (r.byte(h) == 0xE9 || r.byte(h) == 0xFF) return false;

    *why = "the add-a-part native's handler has changed";
    uint32_t p = FIND(h, 0x30, "\x48\x8D\x3D");  // lea rdi, [lock]
    if (!p || r.byte(p + 7) != 0x48 || r.byte(p + 10) != 0xE8) return false;
    d->lock = r.rel32(p, 7), d->lockFn = r.rel32(p + 10, 5);
    p = FIND(h, 0x50, "\xC5\xF8\x29\x01\xE8");  // vmovaps [rcx], xmm0; call add
    const uint32_t tail = FIND(h, 0x60, "\x5F\x5E\xE9");
    if (!p || !tail) return false;
    const uint32_t add = r.rel32(p + 4, 5);
    d->unlockFn = r.rel32(tail + 2, 5);

    *why = "the add-a-part function has changed";
    p = FIND(add, 0x30, "\x89\xD6\xE8");  // mov esi, edx; call lookup
    if (!p) return false;
    d->lookup = r.rel32(p + 2, 5);
    p = FIND(add, 0x40, "\x8B\x88");  // mov ecx, [rax + id]
    if (!p || r.byte(p + 6) != 0xE8) return false;
    d->objId = r.u32(p + 2);
    d->comp = r.rel32(p + 6, 5);
    p = FIND(add, 0x50, "\x89\xF2\x48\x83\xC4");  // mov edx, esi; add rsp, N; pop rsi; jmp part add
    if (!p || r.byte(p + 6) != 0x5E || r.byte(p + 7) != 0xE9) return false;
    const uint32_t partAdd = r.rel32(p + 7, 5);

    *why = "the catalogue lookup has changed";
    if (!partAdd || !IS(partAdd + 2, "\x48\x8B\x05")) return false;  // mov rax, [catalogue]
    d->catalogue = r.rel32(partAdd + 2, 7);
    p = FIND(partAdd, 0x50, "\x4C\x8B\x15");  // mov r10, [record base]
    if (!p) return false;
    d->recordBase = r.rel32(p, 7);
    if (!FIND(partAdd, 0x40, "\x44\x8B\x40\x14") || !FIND(partAdd, 0x40, "\x4C\x8B\x48\x18") ||
        !FIND(partAdd, 0x60, "\x39\x56\x20") || !FIND(partAdd, 0xD0, "\x80\x78\x19\x01"))
        return false;  // count +0x14, offsets +0x18, id +0x20, "alone" byte +0x19
    p = FIND(partAdd, 0xD0, "\x41\xB1\x01\x5F\x5E\xE9");  // mov r9b, 1; pop; pop; jmp apply
    if (!p) return false;
    d->apply = r.rel32(p + 5, 5);

    *why = "the part component's layout has changed";
    p = FIND(d->apply, 0x40, "\x8B\x89");                    // mov ecx, [rcx + count]
    const uint32_t q = FIND(d->apply, 0x40, "\x48\x8B\x96");  // mov rdx, [rsi + list]
    const uint32_t s = FIND(d->apply, 0x50, "\x48\x8B\x86");  // mov rax, [rsi + waiting to come off]
    const uint32_t t = s ? FIND(s + 7, 0x50, "\x48\x8B\x86") : 0;  // mov rax, [rsi + waiting to go on]
    if (!p || !q || !s || !t) return false;
    d->count = r.u32(p + 2), d->list = r.u32(q + 3), d->pendingRemove = r.u32(s + 3), d->pendingAdd = r.u32(t + 3);
    if (d->list != d->count + 4 || d->pendingRemove != d->pendingAdd + 8) return false;

    *why = "the remove-a-part native has changed";
    if (!rh || r.byte(rh) == 0xE9 || r.byte(rh) == 0xFF) return false;
    p = FIND(rh, 0x50, "\xC5\xF8\x29\x01\xE8");
    if (!p) return false;
    const uint32_t rm = r.rel32(p + 4, 5);
    p = FIND(rm, 0x50, "\x89\xF2\x45\x31\xC0\x48\x83\xC4");  // mov edx, esi; xor r8d, r8d; add rsp, N
    if (!p || r.byte(p + 9) != 0x5E || r.byte(p + 10) != 0xE9) return false;
    d->remove = r.rel32(p + 10, 5);
    if (!d->remove || !IS(d->remove, "\x41\x57\x41\x56")) return false;  // push r15; push r14

    *why = "a function it names is outside the image";
    for (uint32_t at : {d->lock, d->lockFn, d->unlockFn, d->lookup, d->comp, d->catalogue, d->recordBase, d->apply})
        if (!at) return false;
    *why = "";
    return true;
}

}  // namespace vh::handlers
