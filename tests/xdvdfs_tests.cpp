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

    bool rejected = false;
    try {
        (void)parse_xdvdfs_volume(std::vector<std::uint8_t>(descriptor + sector, 0));
    } catch (const std::runtime_error&) {
        rejected = true;
    }
    assert(rejected);

    // A non-empty root table that points beyond the image must be rejected.
    image[descriptor + 0x14] = 1;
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
