#include "nr360/xex.hpp"

#include <cassert>
#include <cstdint>
#include <optional>
#include <stdexcept>
#include <vector>

static void put_be32(std::vector<std::uint8_t>& bytes, std::size_t offset,
                     std::uint32_t value) {
    bytes[offset] = static_cast<std::uint8_t>(value >> 24);
    bytes[offset + 1] = static_cast<std::uint8_t>(value >> 16);
    bytes[offset + 2] = static_cast<std::uint8_t>(value >> 8);
    bytes[offset + 3] = static_cast<std::uint8_t>(value);
}

static std::uint32_t get_be32(const std::vector<std::uint8_t>& bytes,
                              std::size_t offset) {
    return (std::uint32_t(bytes[offset]) << 24) |
           (std::uint32_t(bytes[offset + 1]) << 16) |
           (std::uint32_t(bytes[offset + 2]) << 8) |
           std::uint32_t(bytes[offset + 3]);
}

int main() {
    nr360::XexLoadedImage image;
    image.image_base = 0x82000000u;
    image.image.resize(32, 0);
    put_be32(image.image, 0, 0x00001234u); // variable import, ordinal 0x1234
    put_be32(image.image, 4, 0x01005678u); // function thunk, ordinal 0x5678
    put_be32(image.image, 12, 0x7d6903a6u); // mtspr CTR,r11 (preserved)
    put_be32(image.image, 16, 0x4e800420u); // bctr (preserved)

    nr360::XexImportLibrary library;
    library.name = "xboxkrnl.exe";
    library.import_thunks = {0x82000000u, 0x82000004u};

    auto unresolved_image = image;
    const auto resolved = nr360::resolve_xex2_imports(
        image, {library},
        [](const std::string& name, std::uint16_t ordinal, std::uint8_t type)
            -> std::optional<std::uint32_t> {
            assert(name == "xboxkrnl.exe");
            if (type == 0 && ordinal == 0x1234) return 0x8200abcdu;
            if (type == 1 && ordinal == 0x5678) return 0x81234567u;
            return std::nullopt;
        });
    assert(resolved.resolved == 2);
    assert(resolved.unresolved == 0);
    assert(get_be32(image.image, 0) == 0x8200abcdu);
    assert(get_be32(image.image, 4) == 0x3d608123u); // lis r11,0x8123
    assert(get_be32(image.image, 8) == 0x616b4567u); // ori r11,r11,0x4567
    assert(get_be32(image.image, 12) == 0x7d6903a6u); // mtspr CTR unchanged
    assert(get_be32(image.image, 16) == 0x4e800420u); // bctr unchanged

    const auto unresolved = nr360::resolve_xex2_imports(
        unresolved_image, {library},
        [](const std::string&, std::uint16_t, std::uint8_t)
            -> std::optional<std::uint32_t> { return std::nullopt; });
    assert(unresolved.resolved == 0);
    assert(unresolved.unresolved == 2);

    bool rejected = false;
    auto outside = library;
    outside.import_thunks = {0x81000000u};
    try {
        (void)nr360::resolve_xex2_imports(
            image, {outside},
            [](const std::string&, std::uint16_t, std::uint8_t)
                -> std::optional<std::uint32_t> { return 1u; });
    } catch (const std::runtime_error&) {
        rejected = true;
    }
    assert(rejected);

    rejected = false;
    auto invalid_type = image;
    put_be32(invalid_type.image, 0, 0x02001234u);
    auto variable = library;
    variable.import_thunks = {0x82000000u};
    try {
        (void)nr360::resolve_xex2_imports(
            invalid_type, {variable},
            [](const std::string&, std::uint16_t, std::uint8_t)
                -> std::optional<std::uint32_t> { return 1u; });
    } catch (const std::runtime_error&) {
        rejected = true;
    }
    assert(rejected);

    rejected = false;
    auto truncated = unresolved_image;
    truncated.image.resize(12);
    auto function_only = library;
    function_only.import_thunks = {0x82000004u};
    try {
        (void)nr360::resolve_xex2_imports(
            truncated, {function_only},
            [](const std::string&, std::uint16_t, std::uint8_t)
                -> std::optional<std::uint32_t> { return std::nullopt; });
    } catch (const std::runtime_error&) {
        rejected = true;
    }
    assert(rejected);
}
