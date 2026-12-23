#pragma once
#include <cstdint>
#include <string>
#include <vector>
namespace nr360 {
struct XexOptionalHeader { std::uint32_t key{}; std::uint32_t value{}; };
struct XexHeader {
    std::uint32_t module_flags{};
    std::uint32_t pe_data_offset{};
    std::uint32_t security_info_offset{};
    std::vector<XexOptionalHeader> optional_headers;
};
struct XexImportLibrary {
    std::uint32_t id{};
    std::uint32_t version{};
    std::uint32_t minimum_version{};
    std::string name;
    std::vector<std::uint32_t> import_thunks;
};
XexHeader parse_xex2_header(const std::vector<std::uint8_t>& bytes);
const XexOptionalHeader* find_xex_optional_header(
    const XexHeader& header, std::uint32_t key) noexcept;
// Parses import-library metadata only; does not patch IATs or resolve kernel APIs.
std::vector<XexImportLibrary> parse_xex2_import_libraries(
    const std::vector<std::uint8_t>& bytes, const XexHeader& header);
} // namespace nr360
