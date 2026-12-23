#pragma once

#include <cstdint>
#include <string>
#include <vector>

namespace nr360 {

struct XexOptionalHeader {
    std::uint32_t key{};
    std::uint32_t value{};
};

struct XexHeader {
    std::uint32_t module_flags{};
    std::uint32_t pe_data_offset{};
    std::uint32_t security_info_offset{};
    std::vector<XexOptionalHeader> optional_headers;
};

// Reads only the public XEX2 container header and optional-header table.
// It does not decrypt, decompress, map, or execute the image.
XexHeader parse_xex2_header(const std::vector<std::uint8_t>& bytes);

} // namespace nr360
