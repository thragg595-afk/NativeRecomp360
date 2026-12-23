#include "nr360/jit_memory.hpp"

#include <cassert>
#include <cstdint>
#include <stdexcept>
#include <vector>

int main() {
    nr360::JitMemory memory(4096);
    assert(memory.capacity() == 4096);
    const std::vector<std::uint8_t> code{0x1f, 0x20, 0x03, 0xd5};
    memory.write(0, code);
    memory.seal();
    assert(memory.sealed());

    bool rejected = false;
    try { memory.write(0, code); }
    catch (const std::logic_error&) { rejected = true; }
    assert(rejected);

    rejected = false;
    try { memory.write(4095, code); }
    catch (const std::out_of_range&) { rejected = true; }
    assert(rejected);
    return 0;
}
