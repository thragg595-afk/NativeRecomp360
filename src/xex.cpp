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
} // namespace nr360
