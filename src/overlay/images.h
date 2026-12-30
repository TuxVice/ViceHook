// Pictures for the overlay: files and memory decoded with stb_image into straight RGBA frames (a GIF's every frame),
// and the premultiplied BGRA of createTextureFromPixels turned into the same. No host here: the tests use it as it is.
#pragma once
#include <cstdint>
#include <optional>
#include <string>
#include <vector>

namespace vh::overlay {

/** a decoded picture */
struct Image {
    int width = 0, height = 0;
    std::vector<std::vector<uint8_t>> frames;  // straight RGBA, width * height * 4 bytes each
    std::vector<int> delays;                   // each frame's ms, 0 for a still picture
    int duration = 0;                          // one play of every frame, ms

    /** the frame shown MS after the picture started, as browsers play a GIF: forever */
    size_t frameAt(uint64_t ms) const;
};

/** the most a picture keeps of its frames: a longer one plays those that fit */
constexpr size_t kMaxFrameBytes = 64u << 20;

/**
 * decode a picture
 *
 * @param bytes the file
 *
 * @returns {std::optional<Image>} it, or nothing when stb_image can't read it
 */
std::optional<Image> decode(const std::vector<uint8_t>& bytes);

/**
 * a picture's size from its header alone
 *
 * @param bytes the file, or its first part
 * @param width its width
 * @param height its height
 *
 * @returns {bool} it is a picture stb_image reads
 */
bool probe(const std::vector<uint8_t>& bytes, int* width, int* height);

/**
 * premultiplied BGRA (0xAARRGGBB as a uint32) as straight RGBA
 *
 * @param bgra the pixels
 * @param count how many
 *
 * @returns {std::vector<uint8_t>} count * 4 bytes
 */
std::vector<uint8_t> fromPremultipliedBgra(const uint32_t* bgra, size_t count);

/**
 * read a whole file
 *
 * @param path its path
 * @param most the most bytes to read
 *
 * @returns {std::optional<std::vector<uint8_t>>} its bytes, nothing when it can't be read
 */
std::optional<std::vector<uint8_t>> readFile(const std::string& path, size_t most = 256u << 20);

}  // namespace vh::overlay
