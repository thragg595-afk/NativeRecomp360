#include "nr360/xex.hpp"

#include <cassert>
#include <cstdint>
#include <stdexcept>
#include <vector>

static void be32(std::vector<std::uint8_t>& b, std::size_t p, std::uint32_t v) {
    b[p] = std::uint8_t(v >> 24);
    b[p + 1] = std::uint8_t(v >> 16);
    b[p + 2] = std::uint8_t(v >> 8);
    b[p + 3] = std::uint8_t(v);
}

static void le16(std::vector<std::uint8_t>& b, std::size_t p, std::uint16_t v) {
    b[p] = std::uint8_t(v);
    b[p + 1] = std::uint8_t(v >> 8);
}

static void le32(std::vector<std::uint8_t>& b, std::size_t p, std::uint32_t v) {
    b[p] = std::uint8_t(v);
    b[p + 1] = std::uint8_t(v >> 8);
    b[p + 2] = std::uint8_t(v >> 16);
    b[p + 3] = std::uint8_t(v >> 24);
}

static std::vector<std::uint8_t> make_xex() {
    constexpr std::size_t payload = 0x100, image_size = 0x2000, nt = 0x80;
    std::vector<std::uint8_t> b(payload + image_size, 0);
    be32(b, 0, 0x58455832);
    be32(b, 8, payload);
    be32(b, 20, 1);
    be32(b, 24, 0x000003ff);
    be32(b, 28, 0x40);
    be32(b, 0x40, 8);
    b[0x44] = 0;
    b[0x45] = 0;
    b[0x46] = 0;
    b[0x47] = 0;

    b[payload] = 0x4d;
    b[payload + 1] = 0x5a;
    le32(b, payload + 0x3c, nt);
    le32(b, payload + nt, 0x00004550);
    le16(b, payload + nt + 4, 0x01f2);
    le16(b, payload + nt + 6, 1);
    le16(b, payload + nt + 20, 224);
    le16(b, payload + nt + 22, 0x0102);

    const std::size_t opt = nt + 24;
    le16(b, payload + opt, 0x010b);
    le32(b, payload + opt + 16, 0x1000);
    le32(b, payload + opt + 28, 0x82000000);
    le32(b, payload + opt + 56, image_size);
    le32(b, payload + opt + 60, 0x200);
    le16(b, payload + opt + 68, 14);

    const std::size_t sec = opt + 224;
    le32(b, payload + sec + 8, 0x100);
    le32(b, payload + sec + 12, 0x1000);
    le32(b, payload + sec + 16, 0x100);
    le32(b, payload + sec + 20, 0x200);
    b[payload + 0x200] = 0x7f;
    return b;
}

int main() {
    auto bytes = make_xex();
    const auto loaded = nr360::load_xex2_uncompressed_image(bytes);
    assert(loaded.image_base == 0x82000000);
    assert(loaded.entry_point == 0x82001000);
    assert(loaded.image.size() == 0x2000);
    assert(loaded.image[0] == 0x4d); // PE headers are mapped at RVA 0.
    assert(loaded.image[0x1000] == 0x7f); // Raw section data maps to its RVA.
    assert(loaded.image[0x200] == 0); // Raw file offset is not used as an RVA.

    auto short_image = bytes;
    short_image.resize(0x100 + 0x1100);
    const auto zero_filled = nr360::load_xex2_uncompressed_image(short_image);
    assert(zero_filled.image.size() == 0x2000);
    assert(zero_filled.image[0x1000] == 0x7f);
    assert(zero_filled.image[0x1fff] == 0);

    // File-alignment padding may make the on-disk PE payload larger than
    // SizeOfImage; the mapped guest image remains bounded by SizeOfImage.
    auto padded = bytes;
    padded.resize(padded.size() + 0x1000, 0);
    const auto padded_image = nr360::load_xex2_uncompressed_image(padded);
    assert(padded_image.image[0x1000] == 0x7f);

    bool rejected = false;
    auto encrypted = bytes;
    encrypted[0x45] = 0;
    encrypted[0x46] = 0;
    encrypted[0x47] = 1;
    try {
        (void)nr360::load_xex2_uncompressed_image(encrypted);
    } catch (const std::runtime_error&) {
        rejected = true;
    }
    assert(rejected);

    auto malformed = bytes;
    le32(malformed, 0x100 + 0x80 + 24 + 224 + 12, 0x1fff);
    rejected = false;
    try {
        (void)nr360::load_xex2_uncompressed_image(malformed);
    } catch (const std::runtime_error&) {
        rejected = true;
    }
    assert(rejected);

    auto bad_raw_pointer = bytes;
    le32(bad_raw_pointer, 0x100 + 0x80 + 24 + 224 + 20, 0x1fff);
    rejected = false;
    try {
        (void)nr360::load_xex2_uncompressed_image(bad_raw_pointer);
    } catch (const std::runtime_error&) {
        rejected = true;
    }
    assert(rejected);

    auto bad_entry = bytes;
    le32(bad_entry, 0x100 + 0x80 + 24 + 16, 0x2000);
    rejected = false;
    try {
        (void)nr360::load_xex2_uncompressed_image(bad_entry);
    } catch (const std::runtime_error&) {
        rejected = true;
    }
    assert(rejected);

    auto wrapping_base = bytes;
    le32(wrapping_base, 0x100 + 0x80 + 24 + 28, 0xfffff000);
    rejected = false;
    try {
        (void)nr360::load_xex2_uncompressed_image(wrapping_base);
    } catch (const std::runtime_error&) {
        rejected = true;
    }
    assert(rejected);
}
