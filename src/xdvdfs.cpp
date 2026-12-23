#include "nr360/xdvdfs.hpp"

#include <array>
#include <limits>
#include <stdexcept>
#include <unordered_set>

namespace nr360 {
namespace {
constexpr std::uint64_t kSectorSize = 2048;
constexpr std::uint64_t kDescriptorSector = 32;
constexpr std::size_t kDescriptorSize = 2048;
constexpr std::size_t kSecondMagicOffset = 0x7ec;
constexpr std::array<std::uint8_t, 20> kMagic = {
    'M','I','C','R','O','S','O','F','T','*','X','B','O','X','*','M','E','D','I','A'
};

// These are documented game-partition offsets for raw XISO and common XGD layouts.
constexpr std::array<std::uint64_t, 4> kPartitionOffsets = {
    0x00000000ull, 0x0fd90000ull, 0x02080000ull, 0x18300000ull
};

std::uint32_t le32(const std::vector<std::uint8_t>& bytes, std::size_t offset) {
    if (offset > bytes.size() || bytes.size() - offset < 4)
        throw std::runtime_error("truncated XDVDFS field");
    return std::uint32_t(bytes[offset]) |
           (std::uint32_t(bytes[offset + 1]) << 8) |
           (std::uint32_t(bytes[offset + 2]) << 16) |
           (std::uint32_t(bytes[offset + 3]) << 24);
}

std::uint16_t le16(const std::vector<std::uint8_t>& bytes, std::size_t offset) {
    if (offset > bytes.size() || bytes.size() - offset < 2)
        throw std::runtime_error("truncated XDVDFS directory pointer");
    return std::uint16_t(bytes[offset]) |
           (std::uint16_t(bytes[offset + 1]) << 8);
}

bool has_magic(const std::vector<std::uint8_t>& bytes, std::size_t offset) {
    if (offset > bytes.size() || bytes.size() - offset < kMagic.size())
        return false;
    for (std::size_t i = 0; i < kMagic.size(); ++i)
        if (bytes[offset + i] != kMagic[i]) return false;
    return true;
}

std::uint64_t checked_add(std::uint64_t a, std::uint64_t b) {
    if (b > std::numeric_limits<std::uint64_t>::max() - a)
        throw std::runtime_error("XDVDFS offset overflow");
    return a + b;
}

XdvdfsEntry read_entry(const std::vector<std::uint8_t>& image,
                       std::uint64_t table_offset, std::uint32_t table_size,
                       std::uint32_t entry_offset, std::uint64_t partition_offset) {
    if (entry_offset > table_size || table_size - entry_offset < 14)
        throw std::runtime_error("XDVDFS directory entry is outside its table");
    const auto p64 = checked_add(table_offset, entry_offset);
    if (p64 > image.size() || image.size() - static_cast<std::size_t>(p64) < 14)
        throw std::runtime_error("truncated XDVDFS directory entry");
    const auto p = static_cast<std::size_t>(p64);
    const auto name_length = image[p + 13];
    if (name_length == 0 || name_length > 255)
        throw std::runtime_error("invalid XDVDFS filename length");
    const std::uint32_t raw_size = 14u + name_length;
    const std::uint32_t aligned_size = (raw_size + 3u) & ~3u;
    if (aligned_size > table_size - entry_offset ||
        aligned_size > image.size() - p)
        throw std::runtime_error("XDVDFS filename extends beyond its directory table");

    XdvdfsEntry entry;
    entry.start_sector = le32(image, p + 4);
    entry.size = le32(image, p + 8);
    entry.attributes = image[p + 12];
    entry.is_directory = (entry.attributes & 0x10u) != 0;
    entry.name.assign(reinterpret_cast<const char*>(image.data() + p + 14),
                      name_length);

    if (entry.size != 0) {
        const auto data_offset = checked_add(partition_offset,
            std::uint64_t(entry.start_sector) * kSectorSize);
        const auto data_end = checked_add(data_offset, entry.size);
        if (data_end > image.size())
            throw std::runtime_error("XDVDFS entry data extends beyond the image");
    }
    return entry;
}

std::vector<XdvdfsEntry> parse_directory_table(
    const std::vector<std::uint8_t>& image, std::uint64_t partition_offset,
    std::uint32_t directory_sector, std::uint32_t directory_size) {
    if (directory_sector == 0 && directory_size == 0) return {};
    if (directory_sector == 0 || directory_size == 0)
        throw std::runtime_error("inconsistent empty XDVDFS root directory");

    const auto table_offset = checked_add(partition_offset,
        std::uint64_t(directory_sector) * kSectorSize);
    const auto table_end = checked_add(table_offset, directory_size);
    if (table_end > image.size())
        throw std::runtime_error("XDVDFS root directory table exceeds image bounds");

    // Empty XDVDFS directory tables are represented by an all-0xFF
    // first entry (both subtree links are 0xFFFF).
    if (directory_size >= 4 &&
        le16(image, static_cast<std::size_t>(table_offset)) == 0xffffu &&
        le16(image, static_cast<std::size_t>(table_offset) + 2) == 0xffffu)
        return {};

    struct Frame { std::uint32_t offset; unsigned state; };
    std::vector<Frame> stack{{0, 0}};
    std::unordered_set<std::uint32_t> visited;
    std::vector<XdvdfsEntry> entries;

    // In-order traversal. Offset zero is a valid root node; zero is only
    // the on-disk sentinel for a missing child link.
    while (!stack.empty()) {
        auto& frame = stack.back();
        const auto absolute64 = checked_add(table_offset, frame.offset);
        if (frame.offset > directory_size || directory_size - frame.offset < 14 ||
            absolute64 > image.size() || image.size() - static_cast<std::size_t>(absolute64) < 14)
            throw std::runtime_error("XDVDFS directory node is outside its table");
        const auto absolute = static_cast<std::size_t>(absolute64);
        const auto left = le16(image, absolute);
        const auto right = le16(image, absolute + 2);

        auto validate_child = [&](std::uint16_t link) -> std::uint32_t {
            if (link == 0 || link == 0xffffu) return 0;
            const std::uint32_t child = std::uint32_t(link) * 4u;
            if (child > directory_size || directory_size - child < 14)
                throw std::runtime_error("invalid XDVDFS subtree link");
            return child;
        };
        const auto left_offset = validate_child(left);
        const auto right_offset = validate_child(right);

        if (frame.state == 0) {
            if (!visited.insert(frame.offset).second)
                throw std::runtime_error("cyclic or duplicate XDVDFS directory link");
            frame.state = 1;
            if (left_offset != 0) stack.push_back({left_offset, 0});
        } else if (frame.state == 1) {
            entries.push_back(read_entry(image, table_offset, directory_size,
                                         frame.offset, partition_offset));
            frame.state = 2;
            if (right_offset != 0) stack.push_back({right_offset, 0});
        } else {
            stack.pop_back();
        }
    }
    return entries;
}
} // namespace

XdvdfsVolume parse_xdvdfs_volume(const std::vector<std::uint8_t>& image) {
    for (const auto partition_offset : kPartitionOffsets) {
        const auto descriptor_offset = checked_add(partition_offset,
            kDescriptorSector * kSectorSize);
        if (descriptor_offset > image.size() ||
            image.size() - static_cast<std::size_t>(descriptor_offset) < kDescriptorSize)
            continue;
        const auto descriptor = static_cast<std::size_t>(descriptor_offset);
        if (!has_magic(image, descriptor) ||
            !has_magic(image, descriptor + kSecondMagicOffset))
            continue;

        const auto root_sector = le32(image, descriptor + 0x14);
        const auto root_size = le32(image, descriptor + 0x18);
        XdvdfsVolume volume;
        volume.partition_offset = partition_offset;
        volume.root_directory_sector = root_sector;
        volume.root_directory_size = root_size;
        volume.root_entries = parse_directory_table(
            image, partition_offset, root_sector, root_size);
        return volume;
    }
    throw std::runtime_error("no supported XDVDFS volume descriptor found");
}


std::vector<XdvdfsEntry> list_xdvdfs_entries_recursive(
    const std::vector<std::uint8_t>& image, const XdvdfsVolume& volume) {
    std::vector<XdvdfsEntry> result;
    std::unordered_set<std::uint64_t> visited_directories;
    std::size_t directory_count = 0;
    constexpr std::size_t kMaxDirectories = 100000;

    auto directory_key = [](std::uint32_t sector, std::uint32_t size) {
        return (std::uint64_t(sector) << 32) | size;
    };

    auto walk = [&](auto&& self, std::uint32_t sector, std::uint32_t size,
                    const std::string& parent_path) -> void {
        if (sector == 0 && size == 0) return;
        if (sector == 0 || size == 0)
            throw std::runtime_error("inconsistent XDVDFS directory metadata");
        if (++directory_count > kMaxDirectories)
            throw std::runtime_error("XDVDFS directory count limit exceeded");
        if (!visited_directories.insert(directory_key(sector, size)).second)
            throw std::runtime_error("cyclic or shared XDVDFS directory table");

        auto entries = parse_directory_table(image, volume.partition_offset, sector, size);
        for (auto& entry : entries) {
            entry.path = parent_path.empty() ? entry.name : parent_path + "/" + entry.name;
            result.push_back(entry);
            if (entry.is_directory)
                self(self, entry.start_sector, entry.size, entry.path);
        }
    };

    walk(walk, volume.root_directory_sector, volume.root_directory_size, "");
    return result;
}


std::vector<std::uint8_t> read_xdvdfs_file(
    const std::vector<std::uint8_t>& image, const XdvdfsVolume& volume,
    const XdvdfsEntry& entry) {
    if (entry.is_directory)
        throw std::runtime_error("cannot read file data from an XDVDFS directory");
    if (entry.size == 0) return {};
    const auto offset = checked_add(volume.partition_offset,
        std::uint64_t(entry.start_sector) * kSectorSize);
    const auto end = checked_add(offset, entry.size);
    if (end > image.size())
        throw std::runtime_error("XDVDFS file data extends beyond the image");
    const auto begin = image.begin() + static_cast<std::ptrdiff_t>(offset);
    return std::vector<std::uint8_t>(begin,
        begin + static_cast<std::ptrdiff_t>(entry.size));
}

} // namespace nr360
