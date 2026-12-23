#include "nr360/xdvdfs.hpp"

#include <cassert>
#include <cstdint>
#include <stdexcept>
#include <vector>

int main() {
    using namespace nr360;
    constexpr std::size_t sector = 2048;
    constexpr std::size_t descriptor = 32 * sector;
    constexpr char magic[] = "MICROSOFT*XBOX*MEDIA";

    std::vector<std::uint8_t> image(descriptor + sector, 0);
    for (std::size_t i = 0; i < 20; ++i) {
        image[descriptor + i] = static_cast<std::uint8_t>(magic[i]);
        image[descriptor + 0x7ec + i] = static_cast<std::uint8_t>(magic[i]);
    }

    const auto volume = parse_xdvdfs_volume(image);
    assert(volume.partition_offset == 0);
    assert(volume.root_directory_sector == 0);
    assert(volume.root_directory_size == 0);
    assert(volume.root_entries.empty());

    // A one-entry root table: the root node itself is at offset zero.
    std::vector<std::uint8_t> populated(35 * sector, 0);
    for (std::size_t i = 0; i < 20; ++i) {
        populated[descriptor + i] = static_cast<std::uint8_t>(magic[i]);
        populated[descriptor + 0x7ec + i] = static_cast<std::uint8_t>(magic[i]);
    }
    const std::size_t root = 33 * sector;
    populated[descriptor + 0x14] = 33;
    populated[descriptor + 0x18] = 0x00;
    populated[descriptor + 0x19] = 0x08;
    populated[root + 4] = 34; // file data starts at sector 34
    populated[root + 8] = 4;  // four-byte file
    populated[root + 12] = 0x80;
    populated[root + 13] = 4;
    populated[root + 14] = 't';
    populated[root + 15] = 'e';
    populated[root + 16] = 's';
    populated[root + 17] = 't';
    const auto populated_volume = parse_xdvdfs_volume(populated);
    assert(populated_volume.root_entries.size() == 1);
    assert(populated_volume.root_entries[0].name == "test");
    assert(populated_volume.root_entries[0].start_sector == 34);
    assert(populated_volume.root_entries[0].size == 4);
    assert(!populated_volume.root_entries[0].is_directory);

    bool rejected = false;
    try {
        (void)parse_xdvdfs_volume(std::vector<std::uint8_t>(descriptor + sector, 0));
    } catch (const std::runtime_error&) {
        rejected = true;
    }
    assert(rejected);

    // A non-empty root table that points beyond the image must be rejected.
    image[descriptor + 0x14] = 100;
    image[descriptor + 0x18] = 0x00;
    image[descriptor + 0x19] = 0x08;
    image[descriptor + 0x1a] = 0x00;
    image[descriptor + 0x1b] = 0x00;
    rejected = false;
    try {
        (void)parse_xdvdfs_volume(image);
    } catch (const std::runtime_error&) {
        rejected = true;
    }
    assert(rejected);
}
