#pragma once

#include <cstdint>
#include <string>
#include <vector>

namespace nr360 {

struct XdvdfsEntry {
    std::string name;
    std::string path; // Relative path from the volume root; populated by recursive listing.
    std::uint32_t start_sector{};
    std::uint32_t size{};
    std::uint8_t attributes{};
    bool is_directory{};
};

struct XdvdfsVolume {
    std::uint64_t partition_offset{};
    std::uint32_t root_directory_sector{};
    std::uint32_t root_directory_size{};
    std::vector<XdvdfsEntry> root_entries;
};

// Read-only structural inspection of an XDVDFS volume in an image.
// Supports known raw XISO and Xbox 360 XGD partition start offsets.
// Does not bypass disc security, decrypt content, or launch executables.
XdvdfsVolume parse_xdvdfs_volume(const std::vector<std::uint8_t>& image);

// Return all entries, including nested directory contents, with root-relative paths.
std::vector<XdvdfsEntry> list_xdvdfs_entries_recursive(
    const std::vector<std::uint8_t>& image, const XdvdfsVolume& volume);

// Read one regular file's stored bytes from the image. Directories are rejected.
std::vector<std::uint8_t> read_xdvdfs_file(
    const std::vector<std::uint8_t>& image, const XdvdfsVolume& volume,
    const XdvdfsEntry& entry);

} // namespace nr360
