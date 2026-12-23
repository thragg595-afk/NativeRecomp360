#include "nr360/xdvdfs.hpp"

#include <algorithm>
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

    // An empty directory table uses 0xFFFF subtree sentinels.
    std::vector<std::uint8_t> empty_table(34 * sector, 0);
    for (std::size_t i = 0; i < 20; ++i) {
        empty_table[descriptor + i] = static_cast<std::uint8_t>(magic[i]);
        empty_table[descriptor + 0x7ec + i] = static_cast<std::uint8_t>(magic[i]);
    }
    empty_table[descriptor + 0x14] = 33;
    empty_table[descriptor + 0x18] = 0x00;
    empty_table[descriptor + 0x19] = 0x08;
    std::fill(empty_table.begin() + 33 * sector,
              empty_table.begin() + 33 * sector + 4, 0xff);
    const auto empty_volume = parse_xdvdfs_volume(empty_table);
    assert(empty_volume.root_entries.empty());

    // Child nodes need not appear after their parent in the directory table.
    std::vector<std::uint8_t> tree(36 * sector, 0);
    for (std::size_t i = 0; i < 20; ++i) {
        tree[descriptor + i] = static_cast<std::uint8_t>(magic[i]);
        tree[descriptor + 0x7ec + i] = static_cast<std::uint8_t>(magic[i]);
    }
    tree[descriptor + 0x14] = 33;
    tree[descriptor + 0x18] = 48;
    const std::size_t table = 33 * sector;
    auto put16 = [&](std::size_t p, std::uint16_t v) {
        tree[p] = static_cast<std::uint8_t>(v & 0xff);
        tree[p + 1] = static_cast<std::uint8_t>(v >> 8);
    };
    auto put32 = [&](std::size_t p, std::uint32_t v) {
        for (unsigned i = 0; i < 4; ++i)
            tree[p + i] = static_cast<std::uint8_t>(v >> (8 * i));
    };
    // Root "m" points right to "z" at byte 32; "z" points left
    // to "t" at byte 16. This valid tree has a child before its parent.
    put16(table + 2, 8);
    put32(table + 4, 35);
    put32(table + 8, 4);
    tree[table + 12] = 0x80;
    tree[table + 13] = 1;
    tree[table + 14] = 'm';

    put16(table + 32, 4);
    put32(table + 36, 35);
    put32(table + 40, 4);
    tree[table + 44] = 0x80;
    tree[table + 45] = 1;
    tree[table + 46] = 'z';

    put32(table + 20, 35);
    put32(table + 24, 4);
    tree[table + 28] = 0x80;
    tree[table + 29] = 1;
    tree[table + 30] = 't';

    const auto tree_volume = parse_xdvdfs_volume(tree);
    assert(tree_volume.root_entries.size() == 3);
    assert(tree_volume.root_entries[0].name == "m");
    assert(tree_volume.root_entries[1].name == "t");
    assert(tree_volume.root_entries[2].name == "z");


    // Recursive listing descends into a child directory and preserves paths.
    std::vector<std::uint8_t> nested(36 * sector, 0);
    for (std::size_t i = 0; i < 20; ++i) {
        nested[descriptor + i] = static_cast<std::uint8_t>(magic[i]);
        nested[descriptor + 0x7ec + i] = static_cast<std::uint8_t>(magic[i]);
    }
    nested[descriptor + 0x14] = 33;
    nested[descriptor + 0x18] = 20;
    const std::size_t nested_root = 33 * sector;
    nested[nested_root + 4] = 34; // subdirectory table at sector 34
    nested[nested_root + 8] = 20; // directory table size
    nested[nested_root + 12] = 0x10;
    nested[nested_root + 13] = 3;
    nested[nested_root + 14] = 's';
    nested[nested_root + 15] = 'u';
    nested[nested_root + 16] = 'b';

    const std::size_t child_table = 34 * sector;
    nested[child_table + 4] = 35; // file data at sector 35
    nested[child_table + 8] = 4;
    nested[child_table + 12] = 0x80;
    nested[child_table + 13] = 4;
    nested[child_table + 14] = 't';
    nested[child_table + 15] = 'e';
    nested[child_table + 16] = 's';
    nested[child_table + 17] = 't';

    const auto nested_volume = parse_xdvdfs_volume(nested);
    const auto recursive_entries = list_xdvdfs_entries_recursive(nested, nested_volume);
    assert(recursive_entries.size() == 2);
    assert(recursive_entries[0].path == "sub");
    assert(recursive_entries[0].is_directory);
    assert(recursive_entries[1].path == "sub/test");
    assert(!recursive_entries[1].is_directory);
    const std::size_t file_data = 35 * sector;
    nested[file_data] = 'D';
    nested[file_data + 1] = 'A';
    nested[file_data + 2] = 'T';
    nested[file_data + 3] = 'A';
    const auto file_bytes = read_xdvdfs_file(nested, nested_volume, recursive_entries[1]);
    assert(file_bytes.size() == 4);
    assert(file_bytes[0] == 'D' && file_bytes[1] == 'A' &&
           file_bytes[2] == 'T' && file_bytes[3] == 'A');

    rejected = false;
    try {
        (void)read_xdvdfs_file(nested, nested_volume, recursive_entries[0]);
    } catch (const std::runtime_error&) {
        rejected = true;
    }
    assert(rejected); // directories are not regular file payloads

    XdvdfsEntry out_of_bounds;
    out_of_bounds.start_sector = 0xffffffffu;
    out_of_bounds.size = 4;
    rejected = false;
    try {
        (void)read_xdvdfs_file(nested, nested_volume, out_of_bounds);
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
