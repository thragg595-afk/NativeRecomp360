#include "nr360/cpu.hpp"

#include <cassert>
#include <cstdint>
#include <vector>

int main() {
    // Guest memory is big-endian: addi r3,r0,7; addi r4,r3,5; stw r4,0x20(r0); lwz r5,0x20(r0)
    std::vector<std::uint8_t> memory(0x100);
    const std::uint32_t program[] = {0x38600007u, 0x38830005u, 0x90800020u, 0x80a00020u};
    for (unsigned i = 0; i < 4; ++i) {
        const auto w = program[i];
        memory[i * 4] = static_cast<std::uint8_t>(w >> 24);
        memory[i * 4 + 1] = static_cast<std::uint8_t>(w >> 16);
        memory[i * 4 + 2] = static_cast<std::uint8_t>(w >> 8);
        memory[i * 4 + 3] = static_cast<std::uint8_t>(w);
    }

    nr360::CpuState state{};
    nr360::Interpreter interpreter(memory);
    interpreter.step(state);
    assert(state.gpr[3] == 7 && state.pc == 4);
    interpreter.step(state);
    assert(state.gpr[4] == 12 && state.pc == 8);
    interpreter.step(state);
    assert(memory[0x20] == 0 && memory[0x21] == 0 && memory[0x22] == 0 && memory[0x23] == 12);
    interpreter.step(state);
    assert(state.gpr[5] == 12 && state.pc == 16);
}
