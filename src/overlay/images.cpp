#include "overlay/images.h"

#include <stb/stb_image.h>

#include <algorithm>
#include <cstring>
#include <fstream>

namespace vh::overlay {

size_t Image::frameAt(uint64_t ms) const {
    if (frames.size() < 2 || duration <= 0) return 0;
    uint64_t t = ms % static_cast<uint64_t>(duration);
    for (size_t i = 0; i < delays.size(); i++) {
        if (t < static_cast<uint64_t>(delays[i])) return i;
        t -= static_cast<uint64_t>(delays[i]);
    }
    return frames.size() - 1;
}

std::optional<Image> decode(const std::vector<uint8_t>& bytes) {
    if (bytes.empty() || bytes.size() > INT32_MAX) return std::nullopt;
    const auto* data = bytes.data();
    const int len = static_cast<int>(bytes.size());
    Image img;
    const bool gif = bytes.size() > 6 && std::memcmp(data, "GIF8", 4) == 0;
    if (gif) {
        int* delays = nullptr;
        int w = 0, h = 0, n = 0, comp = 0;
        stbi_uc* all = stbi_load_gif_from_memory(data, len, &delays, &w, &h, &n, &comp, 4);
        if (all && w > 0 && h > 0 && n > 0) {
            const size_t frame = static_cast<size_t>(w) * h * 4;
            img.width = w, img.height = h;
            for (int i = 0; i < n && (static_cast<size_t>(i) + 1) * frame <= kMaxFrameBytes; i++) {
                img.frames.emplace_back(all + static_cast<size_t>(i) * frame, all + (static_cast<size_t>(i) + 1) * frame);
                // a delay under 20 ms is 100 ms, as browsers show it
                const int d = delays ? delays[i] : 100;
                img.delays.push_back(n > 1 ? (d < 20 ? 100 : d) : 0);
            }
            for (int d : img.delays) img.duration += d;
        }
        stbi_image_free(all);
        stbi_image_free(delays);
        if (!img.frames.empty()) return img;
    }
    int w = 0, h = 0, comp = 0;
    stbi_uc* px = stbi_load_from_memory(data, len, &w, &h, &comp, 4);
    if (!px) return std::nullopt;
    img.width = w, img.height = h;
    img.frames.emplace_back(px, px + static_cast<size_t>(w) * h * 4);
    img.delays.push_back(0);
    stbi_image_free(px);
    return img;
}

bool probe(const std::vector<uint8_t>& bytes, int* width, int* height) {
    int comp = 0;
    return !bytes.empty() && bytes.size() <= INT32_MAX &&
           stbi_info_from_memory(bytes.data(), static_cast<int>(bytes.size()), width, height, &comp) != 0;
}

std::vector<uint8_t> fromPremultipliedBgra(const uint32_t* bgra, size_t count) {
    std::vector<uint8_t> out(count * 4);
    for (size_t i = 0; i < count; i++) {
        const uint32_t p = bgra[i];
        const uint32_t a = p >> 24, r = (p >> 16) & 0xFF, g = (p >> 8) & 0xFF, b = p & 0xFF;
        uint8_t* o = &out[i * 4];
        if (a == 0) {
            o[0] = o[1] = o[2] = o[3] = 0;
            continue;
        }
        auto un = [a](uint32_t c) { return static_cast<uint8_t>(std::min<uint32_t>(255, (c * 255 + a / 2) / a)); };
        o[0] = un(r), o[1] = un(g), o[2] = un(b), o[3] = static_cast<uint8_t>(a);
    }
    return out;
}

std::optional<std::vector<uint8_t>> readFile(const std::string& path, size_t most) {
    std::ifstream in(path, std::ios::binary | std::ios::ate);
    if (!in) return std::nullopt;
    const auto size = in.tellg();
    if (size < 0 || static_cast<size_t>(size) > most) return std::nullopt;
    std::vector<uint8_t> out(static_cast<size_t>(size));
    in.seekg(0);
    if (!in.read(reinterpret_cast<char*>(out.data()), size)) return std::nullopt;
    return out;
}

}  // namespace vh::overlay
