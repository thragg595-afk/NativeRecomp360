#include "nr360/guest_memory.hpp"

#include <cassert>
#include <cstdint>
#include <stdexcept>
#include <vector>

int main() {
    using nr360::GuestMemory;
    GuestMemory memory(0x100, 0x80000000u);

    memory.write8(0x80000000u, 0x12);
    memory.write16(0x80000002u, 0x3456);
    memory.write32(0x80000004u, 0x789abcdeu);

    assert(memory.read8(0x80000000u) == 0x12);
    assert(memory.read16(0x80000002u) == 0x3456);
    assert(memory.read32(0x80000004u) == 0x789abcdeu);
    assert(memory.bytes()[4] == 0x78 && memory.bytes()[7] == 0xde);

    const std::vector<std::uint8_t> payload{1, 2, 3, 4, 5};
    memory.write_bytes(0x80000020u, payload);
    assert(memory.read_bytes(0x80000020u, payload.size()) == payload);

    bool rejected = false;
    bool unaligned = false;
    try { (void)memory.read16(0x80000001u); }
    catch (const std::out_of_range&) { unaligned = true; }
    assert(unaligned);

    unaligned = false;
    try { (void)memory.read32(0x80000002u); }
    catch (const std::out_of_range&) { unaligned = true; }
    assert(unaligned);

    unaligned = false;
    try { memory.write16(0x80000003u, 0x1234); }
    catch (const std::out_of_range&) { unaligned = true; }
    assert(unaligned);

    unaligned = false;
    try { memory.write32(0x80000006u, 0x12345678u); }
    catch (const std::out_of_range&) { unaligned = true; }
    assert(unaligned);
    try { (void)memory.read8(0x7fffffffu); }
    catch (const std::out_of_range&) { rejected = true; }
    assert(rejected);

    rejected = false;
    try { (void)memory.read32(0x800000feu); }
    catch (const std::out_of_range&) { rejected = true; }
    assert(rejected);

    rejected = false;
    try { memory.write_bytes(0x800000feu, payload); }
    catch (const std::out_of_range&) { rejected = true; }
    assert(rejected);

    rejected = false;
    try { GuestMemory invalid(8, 0xfffffffcu); }
    catch (const std::invalid_argument&) { rejected = true; }
    assert(rejected);

    GuestMemory xbox_ram = GuestMemory::create_xbox360(16ull * 1024ull * 1024ull);
    assert(xbox_ram.size() == 16ull * 1024ull * 1024ull);

    rejected = false;
    try { (void)GuestMemory::create_xbox360(GuestMemory::xbox360_ram_capacity + 1); }
    catch (const std::invalid_argument&) { rejected = true; }
    assert(rejected);

    GuestMemory empty(0);
    assert(empty.size() == 0);
    return 0;
}
