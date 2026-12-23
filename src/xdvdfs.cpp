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

std::vector<XdvdfsEntry> parse_root_entries(
    const std::vector<std::uint8_t>& image, std::uint64_t partition_offset,
    std::uint32_t root_sector, std::uint32_t root_size) {
    if (root_sector == 0 && root_size == 0) return {};
    if (root_sector == 0 || root_size == 0)
        throw std::runtime_error("inconsistent empty XDVDFS root directory");

    const auto table_offset = checked_add(partition_offset,
        std::uint64_t(root_sector) * kSectorSize);
    const auto table_end = checked_add(table_offset, root_size);
    if (table_end > image.size())
        throw std::runtime_error("XDVDFS root directory table exceeds image bounds");

    std::vector<XdvdfsEntry> entries;
    std::vector<std::uint32_t> pending;
    std::unordered_set<std::uint32_t> visited;
    std::uint32_t current = 0;

    // In-order traversal of the directory's documented binary search tree.
    while (current != 0 || !pending.empty()) {
        while (current != 0) {
            if (!visited.insert(current).second)
                throw std::runtime_error("cyclic or duplicate XDVDFS directory link");
            if (current > root_size || root_size - current < 14)
                throw std::runtime_error("XDVDFS subtree link is outside its table");
            const auto absolute = static_cast<std::size_t>(table_offset + current);
            const auto left = le16(image, absolute);
            const auto right = le16(image, absolute + 2);
            if (left != 0) {
                const std::uint32_t child = std::uint32_t(left) * 4u;
                if (child <= current || child >= root_size)
                    throw std::runtime_error("invalid XDVDFS left subtree link");
            }
            if (right != 0) {
                const std::uint32_t child = std::uint32_t(right) * 4u;
                if (child <= current || child >= root_size)
                    throw std::runtime_error("invalid XDVDFS right subtree link");
            }
            pending.push_back(current);
            current = left == 0 ? 0 : std::uint32_t(left) * 4u;
        }

        current = pending.back();
        pending.pop_back();
        const auto entry = read_entry(image, table_offset, root_size,
                                      current, partition_offset);
        entries.push_back(entry);
        const auto absolute = static_cast<std::size_t>(table_offset + current);
        const auto right = le16(image, absolute + 2);
        current = right == 0 ? 0 : std::uint32_t(right) * 4u;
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
        volume.root_entries = parse_root_entries(
            image, partition_offset, root_sector, root_size);
        return volume;
    }
    throw std::runtime_error("no supported XDVDFS volume descriptor found");
}

} // namespace nr360
