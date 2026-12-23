#include "nr360/ppc_decoder.hpp"
#include "nr360/guest_memory.hpp"
#include "nr360/xex.hpp"
#include "nr360/xdvdfs.hpp"

#include <cstdint>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <iomanip>
#include <iostream>
#include <iterator>
#include <string>
#include <stdexcept>
#include <vector>
#include <unordered_set>
#include <utility>

namespace {
std::vector<std::uint8_t> read_file(const std::string& path) {
    std::ifstream input(path, std::ios::binary);
    if (!input) throw std::runtime_error("cannot open input file: " + path);
    return {std::istreambuf_iterator<char>(input), std::istreambuf_iterator<char>()};
}

int load_xex(const std::string& path) {
    auto bytes = read_file(path);
    auto image = nr360::load_xex2_uncompressed_image(bytes);
    const auto base = image.image_base;
    const auto entry = image.entry_point;
    nr360::GuestMemory memory(std::move(image.image), base);
    std::cout << "Loaded XEX2 PE32 PowerPC image into guest memory\n"
              << "Image base: 0x" << std::hex << base << "\n"
              << "Entry point: 0x" << entry << "\n"
              << std::dec << "Mapped bytes: " << memory.size() << "\n"
              << "This validates and maps the image only; it does not resolve imports or execute the title.\n";
    return 0;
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

void validate_output_relative_path(const std::filesystem::path& relative) {
    if (relative.empty() || relative.is_absolute() || relative.has_root_name() ||
        relative.has_root_directory())
        throw std::runtime_error("unsafe XDVDFS output path");

    for (const auto& component : relative) {
        const auto part = component.string();
        if (part.empty() || part == "." || part == ".." ||
            part.find('/') != std::string::npos ||
            part.find('\\') != std::string::npos ||
            part.find(':') != std::string::npos ||
            part.find('\0') != std::string::npos)
            throw std::runtime_error("unsafe XDVDFS path component");
    }
}

int extract_xdvdfs(const std::string& image_path, const std::string& output_path) {
    const auto bytes = read_file(image_path);
    const auto volume = nr360::parse_xdvdfs_volume(bytes);
    const auto entries = nr360::list_xdvdfs_entries_recursive(bytes, volume);
    const std::filesystem::path root(output_path);

    if (std::filesystem::exists(root))
        throw std::runtime_error("output directory already exists; choose a new empty path");
    if (!std::filesystem::create_directories(root))
        throw std::runtime_error("cannot create output directory: " + output_path);

    std::size_t directory_count = 0;
    std::size_t file_count = 0;
    std::unordered_set<std::string> seen_paths;

    for (const auto& entry : entries) {
        if (entry.name.find('/') != std::string::npos ||
            entry.name.find('\\') != std::string::npos ||
            entry.name.find(':') != std::string::npos ||
            entry.name.find('\0') != std::string::npos ||
            entry.name == "." || entry.name == "..")
            throw std::runtime_error("unsafe XDVDFS filename");
        const std::filesystem::path relative(entry.path);
        validate_output_relative_path(relative);
        if (!seen_paths.insert(relative.generic_string()).second)
            throw std::runtime_error("duplicate XDVDFS path");
        const auto destination = root / relative;

        if (entry.is_directory) {
            if (std::filesystem::exists(destination) &&
                !std::filesystem::is_directory(destination))
                throw std::runtime_error("XDVDFS directory conflicts with an existing file");
            std::filesystem::create_directories(destination);
            ++directory_count;
        }
    }

    for (const auto& entry : entries) {
        if (entry.is_directory) continue;
        const std::filesystem::path relative(entry.path);
        validate_output_relative_path(relative);
        const auto destination = root / relative;
        std::filesystem::create_directories(destination.parent_path());
        if (std::filesystem::exists(destination))
            throw std::runtime_error("duplicate or conflicting XDVDFS output path");

        const auto payload = nr360::read_xdvdfs_file(bytes, volume, entry);
        std::ofstream output(destination, std::ios::binary | std::ios::trunc);
        if (!output) throw std::runtime_error("cannot create extracted file: " + destination.string());
        if (!payload.empty())
            output.write(reinterpret_cast<const char*>(payload.data()),
                         static_cast<std::streamsize>(payload.size()));
        if (!output) throw std::runtime_error("failed writing extracted file: " + destination.string());
        ++file_count;
    }

    std::cout << "Extracted " << file_count << " files and " << directory_count
              << " directories to " << root.string() << "\n"
              << "Note: raw stored file bytes only; no decryption, decompression, or security bypass.\n";
    return 0;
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
        if (argc == 3 && std::string(argv[1]) == "load-xex")
            return load_xex(argv[2]);
        if (argc == 3 && std::string(argv[1]) == "inspect-xdvdfs")
            return inspect_xdvdfs(argv[2]);
        if (argc == 4 && std::string(argv[1]) == "extract-xdvdfs")
            return extract_xdvdfs(argv[2], argv[3]);

        if (argc < 2) {
            std::cerr << "Usage:\n"
                      << "  nr360 <PowerPC instruction word in hex> [word ...]\n"
                      << "  nr360 inspect-xex <file.xex>\n"
                      << "  nr360 load-xex <uncompressed-unencrypted-file.xex>\n"
                      << "  nr360 inspect-xdvdfs <disc-image>\n"
                      << "  nr360 extract-xdvdfs <disc-image> <new-output-directory>\n";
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
