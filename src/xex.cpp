#include "nr360/xex.hpp"

#include <stdexcept>

namespace nr360 {
namespace {
std::uint32_t be32(const std::vector<std::uint8_t>& b, std::size_t p) {
    if (p > b.size() || b.size() - p < 4)
        throw std::runtime_error("truncated XEX2 header");
    return (std::uint32_t(b[p]) << 24) | (std::uint32_t(b[p + 1]) << 16) |
           (std::uint32_t(b[p + 2]) << 8) | std::uint32_t(b[p + 3]);
}
}

XexHeader parse_xex2_header(const std::vector<std::uint8_t>& bytes) {
    if (bytes.size() < 24)
        throw std::runtime_error("XEX2 header is shorter than its fixed header");
    if (be32(bytes, 0) != 0x58455832u)
        throw std::runtime_error("invalid XEX2 magic");

    const std::uint32_t count = be32(bytes, 20);
    if (count > (bytes.size() - 24) / 8)
        throw std::runtime_error("XEX2 optional-header table is truncated");

    XexHeader result;
    result.module_flags = be32(bytes, 4);
    result.pe_data_offset = be32(bytes, 8);
    result.security_info_offset = be32(bytes, 16);
    result.optional_headers.reserve(count);
    for (std::uint32_t n = 0; n < count; ++n) {
        const std::size_t p = 24 + std::size_t(n) * 8;
        result.optional_headers.push_back({be32(bytes, p), be32(bytes, p + 4)});
    }
    return result;
}

} // namespace nr360
