#include "nr360/jit_memory.hpp"

#include <cstdint>
#include <stdexcept>
#include <vector>

int main() {
    nr360::JitMemory memory(4096);
    if (memory.capacity() != 4096) return 1;

    const std::vector<std::uint8_t> code{0x1f, 0x20, 0x03, 0xd5};

    bool rejected = false;
    try {
        memory.write(4095, code);
    } catch (const std::out_of_range&) {
        rejected = true;
    }
    if (!rejected) return 2;

    memory.write(0, code);
    memory.seal();
    if (!memory.sealed()) return 3;

    rejected = false;
    try {
        memory.write(0, code);
    } catch (const std::logic_error&) {
        rejected = true;
    }
    if (!rejected) return 4;

    return 0;
}
