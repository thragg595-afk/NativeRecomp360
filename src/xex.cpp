#include "nr360/xex.hpp"
#include <algorithm>
#include <stdexcept>
#include <utility>
namespace nr360 {
namespace {
std::uint32_t be32(const std::vector<std::uint8_t>& b, std::size_t p) {
    if (p > b.size() || b.size() - p < 4) throw std::runtime_error("truncated XEX2 field");
    return (std::uint32_t(b[p]) << 24) | (std::uint32_t(b[p+1]) << 16) |
           (std::uint32_t(b[p+2]) << 8) | std::uint32_t(b[p+3]);
}
void write_be32(std::vector<std::uint8_t>& bytes, std::size_t p, std::uint32_t value) {
    if (p > bytes.size() || bytes.size() - p < 4)
        throw std::runtime_error("XEX import patch is outside the loaded image");
    bytes[p] = static_cast<std::uint8_t>(value >> 24);
    bytes[p + 1] = static_cast<std::uint8_t>(value >> 16);
    bytes[p + 2] = static_cast<std::uint8_t>(value >> 8);
    bytes[p + 3] = static_cast<std::uint8_t>(value);
}
std::uint16_t be16(const std::vector<std::uint8_t>& b, std::size_t p) {
    if (p > b.size() || b.size() - p < 2) throw std::runtime_error("truncated XEX2 halfword");
    return static_cast<std::uint16_t>((std::uint16_t(b[p]) << 8) | b[p+1]);
}
}
XexHeader parse_xex2_header(const std::vector<std::uint8_t>& bytes) {
    if (bytes.size() < 24) throw std::runtime_error("XEX2 header is shorter than its fixed header");
    if (be32(bytes, 0) != 0x58455832u) throw std::runtime_error("invalid XEX2 magic");
    const std::uint32_t count = be32(bytes, 20);
    if (count > (bytes.size() - 24) / 8) throw std::runtime_error("XEX2 optional-header table is truncated");
    XexHeader result;
    result.module_flags = be32(bytes, 4);
    result.pe_data_offset = be32(bytes, 8);
    result.security_info_offset = be32(bytes, 16);
    result.optional_headers.reserve(count);
    for (std::uint32_t n=0; n<count; ++n) {
        const std::size_t p=24+std::size_t(n)*8;
        result.optional_headers.push_back({be32(bytes,p),be32(bytes,p+4)});
    }
    return result;
}
const XexOptionalHeader* find_xex_optional_header(const XexHeader& header,
                                                   std::uint32_t key) noexcept {
    const auto it=std::find_if(header.optional_headers.begin(),header.optional_headers.end(),
        [key](const XexOptionalHeader& item){return item.key==key;});
    return it==header.optional_headers.end()?nullptr:&*it;
}
std::vector<XexImportLibrary> parse_xex2_import_libraries(
    const std::vector<std::uint8_t>& bytes, const XexHeader& header) {
    constexpr std::uint32_t kKey=0x000103ffu;
    const auto* optional=find_xex_optional_header(header,kKey);
    if (!optional) return {};
    const std::size_t payload=optional->value;
    const auto payload_size=be32(bytes,payload);
    if (payload_size<12 || payload>bytes.size() || payload_size>bytes.size()-payload)
        throw std::runtime_error("invalid XEX2 import-libraries payload bounds");
    const auto string_size=be32(bytes,payload+4);
    const auto string_count=be32(bytes,payload+8);
    if (string_size>payload_size-12) throw std::runtime_error("XEX2 import string table exceeds payload");
    // Every encoded name needs at least its terminating NUL byte.
    if (string_count > string_size)
        throw std::runtime_error("XEX2 import string count exceeds string-table capacity");
    std::vector<std::string> names;
    names.reserve(string_count);
    std::size_t cursor=payload+12;
    const std::size_t string_end=cursor+string_size;
    for (std::uint32_t i=0;i<string_count;++i) {
        if (cursor>=string_end) throw std::runtime_error("XEX2 import string table has too few names");
        auto end=cursor;
        while (end<string_end && bytes[end]!=0) ++end;
        if (end==string_end) throw std::runtime_error("unterminated XEX2 import library name");
        names.emplace_back(reinterpret_cast<const char*>(bytes.data()+cursor),end-cursor);
        cursor=end+1;
        const auto relative=cursor-(payload+12);
        cursor+=(4-(relative&3u))&3u;
        if (cursor>string_end) throw std::runtime_error("XEX2 import string padding exceeds table");
    }
    std::vector<XexImportLibrary> result;
    std::size_t record=payload+12+string_size;
    const std::size_t payload_end=payload+payload_size;
    while (record<payload_end) {
        if (payload_end-record<0x28) throw std::runtime_error("truncated XEX2 import-library record");
        const auto record_size=be32(bytes,record);
        if (record_size<0x28 || record_size>payload_end-record)
            throw std::runtime_error("invalid XEX2 import-library record size");
        const auto name_index=static_cast<std::uint16_t>(be16(bytes,record+0x24)&0xffu);
        const auto import_count=be16(bytes,record+0x26);
        if (name_index>=names.size()) throw std::runtime_error("XEX2 import library references missing name");
        if (std::uint64_t(import_count)*4u>record_size-0x28u)
            throw std::runtime_error("XEX2 import thunk table exceeds library record");
        XexImportLibrary lib;
        lib.id=be32(bytes,record+0x18);
        lib.version=be32(bytes,record+0x1c);
        lib.minimum_version=be32(bytes,record+0x20);
        lib.name=names[name_index];
        lib.import_thunks.reserve(import_count);
        for (std::uint16_t i=0;i<import_count;++i)
            lib.import_thunks.push_back(be32(bytes,record+0x28+std::size_t(i)*4));
        result.push_back(std::move(lib));
        record+=record_size;
    }
    return result;
}


XexImportResolutionResult resolve_xex2_imports(
    XexLoadedImage& image, const std::vector<XexImportLibrary>& libraries,
    const XexImportResolver& resolver) {
    if (!resolver) throw std::invalid_argument("XEX import resolver is empty");

    const std::uint64_t image_end =
        std::uint64_t(image.image_base) + image.image.size();
    if (image_end > (std::uint64_t{1} << 32))
        throw std::invalid_argument("loaded XEX image exceeds the guest address space");

    XexImportResolutionResult result{};
    for (const auto& library : libraries) {
        for (const auto guest_address : library.import_thunks) {
            if (guest_address < image.image_base ||
                std::uint64_t(guest_address) + 4u > image_end)
                throw std::runtime_error("XEX import descriptor is outside the loaded image");
            const auto offset = static_cast<std::size_t>(
                std::uint64_t(guest_address) - image.image_base);
            const auto descriptor =
                (std::uint32_t(image.image[offset]) << 24) |
                (std::uint32_t(image.image[offset + 1]) << 16) |
                (std::uint32_t(image.image[offset + 2]) << 8) |
                std::uint32_t(image.image[offset + 3]);
            const auto type = static_cast<std::uint8_t>(descriptor >> 24);
            const auto ordinal = static_cast<std::uint16_t>(descriptor & 0xffffu);
            if (type > 1u)
                throw std::runtime_error("unsupported XEX import record type");
            if (type == 1u &&
                (offset > image.image.size() || image.image.size() - offset < 16u))
                throw std::runtime_error("XEX function thunk exceeds the loaded image");

            const auto address = resolver(library.name, ordinal, type);
            if (!address) {
                ++result.unresolved;
                continue;
            }

            if (type == 0u) {
                // Variable import: replace the descriptor slot with the
                // resolved guest address.
                write_be32(image.image, offset, *address);
            } else {
                // Function import: replace the first two instructions of
                // the 16-byte PPC thunk with lis r11,hi16 / ori r11,r11,lo16.
                const auto high = static_cast<std::uint16_t>(*address >> 16);
                const auto low = static_cast<std::uint16_t>(*address);
                write_be32(image.image, offset, 0x3d600000u | high);
                write_be32(image.image, offset + 4u, 0x616b0000u | low);
            }
            ++result.resolved;
        }
    }
    return result;
}

XexLoadedImage load_xex2_uncompressed_image(const std::vector<std::uint8_t>& bytes) {
    constexpr std::uint32_t kFileFormatInfo = 0x000003ffu;
    constexpr std::uint32_t kImageBase = 0x00010201u;
    constexpr std::uint32_t kEntryPoint = 0x00010100u;
    constexpr std::uint32_t kMaxImageSize = 256u * 1024u * 1024u;
    const auto header = parse_xex2_header(bytes);
    if (header.pe_data_offset > bytes.size())
        throw std::runtime_error("XEX2 PE payload offset is outside the file");
    const auto* format = find_xex_optional_header(header, kFileFormatInfo);
    if (!format) throw std::runtime_error("XEX2 file-format metadata is required");
    const std::size_t format_offset = format->value;
    const auto format_size = be32(bytes, format_offset);
    if (format_size < 8 || format_offset > bytes.size() ||
        format_size > bytes.size() - format_offset)
        throw std::runtime_error("invalid XEX2 file-format metadata bounds");
    const auto encryption = be16(bytes, format_offset + 4);
    const auto compression = be16(bytes, format_offset + 6);
    if (encryption != 0 || compression != 0)
        throw std::runtime_error("XEX2 loader supports only unencrypted, uncompressed images");

    const std::size_t pe = header.pe_data_offset;
    auto le16 = [&bytes, pe](std::size_t off) -> std::uint16_t {
        if (pe > bytes.size() || off > bytes.size() - pe || bytes.size() - pe - off < 2)
            throw std::runtime_error("truncated XEX2 PE field");
        const auto p = pe + off;
        return static_cast<std::uint16_t>(bytes[p] | (std::uint16_t(bytes[p + 1]) << 8));
    };
    auto le32 = [&bytes, pe](std::size_t off) -> std::uint32_t {
        if (pe > bytes.size() || off > bytes.size() - pe || bytes.size() - pe - off < 4)
            throw std::runtime_error("truncated XEX2 PE field");
        const auto p = pe + off;
        return std::uint32_t(bytes[p]) | (std::uint32_t(bytes[p + 1]) << 8) |
               (std::uint32_t(bytes[p + 2]) << 16) | (std::uint32_t(bytes[p + 3]) << 24);
    };
    if (pe > bytes.size() || bytes.size() - pe < 0x40 ||
        le16(0) != 0x5a4d)
        throw std::runtime_error("XEX2 payload does not contain a valid DOS/PE image");
    const auto nt = le32(0x3c);
    if (nt > bytes.size() - pe || bytes.size() - pe - nt < 24)
        throw std::runtime_error("XEX2 PE NT headers are outside the payload");
    if (le32(nt) != 0x00004550u)
        throw std::runtime_error("invalid PE signature in XEX2 payload");
    const auto machine = le16(nt + 4);
    const auto section_count = le16(nt + 6);
    const auto optional_size = le16(nt + 20);
    const auto characteristics = le16(nt + 22);
    if (machine != 0x01f2u || (characteristics & 0x0100u) == 0)
        throw std::runtime_error("PE image is not 32-bit big-endian PowerPC");
    if (section_count == 0 || section_count > 96 || optional_size < 96)
        throw std::runtime_error("unsupported or invalid PE section/optional-header count");
    const std::size_t opt = std::size_t(nt) + 24;
    if (opt > bytes.size() - pe || optional_size > bytes.size() - pe - opt)
        throw std::runtime_error("truncated PE optional header");
    if (le16(opt) != 0x010bu)
        throw std::runtime_error("XEX PE image is not PE32");
    const auto pe_entry = le32(opt + 16);
    const auto pe_base = le32(opt + 28);
    const auto image_size = le32(opt + 56);
    const auto headers_size = le32(opt + 60);
    const auto subsystem = le16(opt + 68);
    if (subsystem != 14u)
        throw std::runtime_error("PE subsystem is not Xbox 360");
    if (image_size == 0 || image_size > kMaxImageSize || headers_size == 0 ||
        headers_size > image_size || headers_size > bytes.size() - pe)
        throw std::runtime_error("invalid PE image/header size");
    const std::size_t section_table = opt + optional_size;
    const std::size_t section_bytes = std::size_t(section_count) * 40u;
    if (section_table > bytes.size() - pe ||
        section_bytes > bytes.size() - pe - section_table ||
        section_table + section_bytes > headers_size)
        throw std::runtime_error("PE section table exceeds image headers");

    const std::size_t payload_size = bytes.size() - pe;
    if (payload_size < headers_size)
        throw std::runtime_error("XEX2 uncompressed PE payload is shorter than its PE headers");

    // Validate every section's RVA range and file-backed raw-data range before
    // allocating/copying. PE section raw pointers are relative to the PE image.
    for (std::uint16_t i = 0; i < section_count; ++i) {
        const std::size_t section = section_table + std::size_t(i) * 40u;
        const auto virtual_size = le32(section + 8);
        const auto virtual_address = le32(section + 12);
        const auto raw_size = le32(section + 16);
        const auto raw_pointer = le32(section + 20);
        const std::uint64_t span = std::max(virtual_size, raw_size);
        if (virtual_address > image_size || span > image_size - virtual_address)
            throw std::runtime_error("PE section exceeds SizeOfImage");
        if (raw_size != 0 &&
            (raw_pointer < headers_size || raw_pointer > payload_size ||
             raw_size > payload_size - raw_pointer))
            throw std::runtime_error("PE section raw data exceeds XEX payload");
    }

    std::uint32_t image_base = pe_base;
    if (const auto* base = find_xex_optional_header(header, kImageBase))
        image_base = base->value;
    const std::uint64_t image_end = std::uint64_t(image_base) + image_size;
    if (image_end > (std::uint64_t{1} << 32))
        throw std::runtime_error("XEX2 image exceeds the 32-bit guest address space");
    if (pe_entry >= image_size)
        throw std::runtime_error("PE entry-point RVA is outside SizeOfImage");
    const auto* entry = find_xex_optional_header(header, kEntryPoint);
    const std::uint64_t computed_entry = entry ? entry->value
                                               : std::uint64_t(image_base) + pe_entry;
    if (computed_entry < image_base || computed_entry >= image_end)
        throw std::runtime_error("XEX2 entry point is outside the loaded image");
    const auto entry_point = static_cast<std::uint32_t>(computed_entry);

    XexLoadedImage result;
    result.image_base = image_base;
    result.entry_point = entry_point;
    result.image.assign(image_size, 0);
    // Copy PE headers at RVA 0, then each section from PointerToRawData to
    // VirtualAddress. The remaining virtual bytes stay zero-initialized.
    std::copy(bytes.begin() + static_cast<std::ptrdiff_t>(pe),
              bytes.begin() + static_cast<std::ptrdiff_t>(pe + headers_size),
              result.image.begin());
    for (std::uint16_t i = 0; i < section_count; ++i) {
        const std::size_t section = section_table + std::size_t(i) * 40u;
        const auto virtual_address = le32(section + 12);
        const auto raw_size = le32(section + 16);
        const auto raw_pointer = le32(section + 20);
        if (raw_size == 0) continue;
        std::copy(bytes.begin() + static_cast<std::ptrdiff_t>(pe + raw_pointer),
                  bytes.begin() + static_cast<std::ptrdiff_t>(pe + raw_pointer + raw_size),
                  result.image.begin() + static_cast<std::ptrdiff_t>(virtual_address));
    }
    return result;
}

} // namespace nr360
