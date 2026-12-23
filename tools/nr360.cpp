#include "nr360/ppc_decoder.hpp"
#include "nr360/xex.hpp"
#include "nr360/xdvdfs.hpp"

#include <cstdint>
#include <cstdlib>
#include <fstream>
#include <iomanip>
#include <iostream>
#include <iterator>
#include <string>
#include <stdexcept>
#include <vector>

namespace {
std::vector<std::uint8_t> read_file(const std::string& path) {
    std::ifstream input(path, std::ios::binary);
    if (!input) throw std::runtime_error("cannot open input file: " + path);
    return {std::istreambuf_iterator<char>(input), std::istreambuf_iterator<char>()};
}

int inspect_xex(const std::string& path) {
    const auto bytes = read_file(path);
    const auto header = nr360::parse_xex2_header(bytes);
    std::cout << "Format: XEX2\n"
              << "File size: " << bytes.size() << " bytes\n"
              << "Module flags: 0x" << std::hex << std::setw(8)
              << std::setfill('0') << header.module_flags << "\n"
              << "PE data offset: 0x" << std::setw(8) << header.pe_data_offset << "\n"
              << "Security info offset: 0x" << std::setw(8)
              << header.security_info_offset << "\n"
              << std::dec << "Optional headers: " << header.optional_headers.size() << "\n";
    for (const auto& entry : header.optional_headers) {
        std::cout << "  key=0x" << std::hex << std::setw(8) << std::setfill('0')
                  << entry.key << " value=0x" << std::setw(8) << entry.value << "\n";
    }
    std::cout << std::dec
              << "Note: metadata inspection only; no decryption, decompression, or execution.\n";
    return 0;
}
}

int inspect_xdvdfs(const std::string& path) {
    const auto bytes = read_file(path);
    const auto volume = nr360::parse_xdvdfs_volume(bytes);
    std::cout << "Format: XDVDFS\n"
              << "Image size: " << bytes.size() << " bytes\n"
              << "Game partition offset: 0x" << std::hex << volume.partition_offset << "\n"
              << "Root directory sector: " << std::dec << volume.root_directory_sector << "\n"
              << "Root directory size: " << volume.root_directory_size << " bytes\n"
              << "Root entries: " << volume.root_entries.size() << "\n";
    for (const auto& entry : volume.root_entries) {
        std::cout << (entry.is_directory ? "[DIR]  " : "[FILE] ")
                  << entry.name << "  sector=" << entry.start_sector
                  << "  size=" << entry.size << "  attributes=0x"
                  << std::hex << static_cast<unsigned>(entry.attributes) << std::dec << "\n";
    }
    const auto all_entries = nr360::list_xdvdfs_entries_recursive(bytes, volume);
    std::cout << "Recursive entries: " << all_entries.size() << "\n";
    for (const auto& entry : all_entries) {
        std::cout << (entry.is_directory ? "[DIR]  " : "[FILE] ")
                  << entry.path << "  sector=" << entry.start_sector
                  << "  size=" << entry.size << "\n";
    }
    std::cout << "Note: read-only filesystem metadata inspection; no security bypass or game execution.\n";
    return 0;
}

int main(int argc, char** argv) {
    try {
        if (argc == 3 && std::string(argv[1]) == "inspect-xex")
            return inspect_xex(argv[2]);
        if (argc == 3 && std::string(argv[1]) == "inspect-xdvdfs")
            return inspect_xdvdfs(argv[2]);

        if (argc < 2) {
            std::cerr << "Usage:\n"
                      << "  nr360 <PowerPC instruction word in hex> [word ...]\n"
                      << "  nr360 inspect-xex <file.xex>\n"
                      << "  nr360 inspect-xdvdfs <disc-image>\n";
            return 2;
        }
        for (int n = 1; n < argc; ++n) {
            char* end = nullptr;
            const auto value = std::strtoul(argv[n], &end, 16);
            if (end == argv[n] || *end != '\0' || value > 0xfffffffful) {
                std::cerr << "Invalid 32-bit hex word: " << argv[n] << '\n';
                return 2;
            }
            const auto decoded = nr360::decode_ppc(static_cast<std::uint32_t>(value));
            std::cout << nr360::describe(decoded) << '\n';
            if (decoded.op == nr360::Op::Unsupported) return 1;
        }
        return 0;
    } catch (const std::exception& error) {
        std::cerr << "Error: " << error.what() << '\n';
        return 1;
    }
}
