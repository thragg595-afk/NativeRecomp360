#pragma once
#include <cstdint>
#include <functional>
#include <optional>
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
struct XexLoadedImage {
    std::uint32_t image_base{};
    std::uint32_t entry_point{};
    std::vector<std::uint8_t> image;
};
struct XexImportLibrary {
    std::uint32_t id{};
    std::uint32_t version{};
    std::uint32_t minimum_version{};
    std::string name;
    // Guest addresses of import descriptors and function thunks, as stored
    // in the XEX import-library table.
    std::vector<std::uint32_t> import_thunks;
};
XexHeader parse_xex2_header(const std::vector<std::uint8_t>& bytes);
const XexOptionalHeader* find_xex_optional_header(
    const XexHeader& header, std::uint32_t key) noexcept;
// Parses import-library metadata only; does not patch IATs or resolve kernel APIs.
std::vector<XexImportLibrary> parse_xex2_import_libraries(
    const std::vector<std::uint8_t>& bytes, const XexHeader& header);
struct XexImportResolutionResult {
    std::size_t resolved{};
    std::size_t unresolved{};
};
// Applies caller-resolved imports to an already mapped image. Type 0 records
// are variable slots; type 1 records are PPC function thunks. Unresolved
// imports are left unchanged so the caller can decide how to handle them.
using XexImportResolver = std::function<std::optional<std::uint32_t>(
    const std::string&, std::uint16_t, std::uint8_t)>;
XexImportResolutionResult resolve_xex2_imports(
    XexLoadedImage& image, const std::vector<XexImportLibrary>& libraries,
    const XexImportResolver& resolver);

// Loads only XEX2 images whose file-format metadata explicitly declares no encryption and no compression.
// The returned byte vector is laid out by guest RVA, ready to be copied into GuestMemory at image_base.
XexLoadedImage load_xex2_uncompressed_image(const std::vector<std::uint8_t>& bytes);
} // namespace nr360
