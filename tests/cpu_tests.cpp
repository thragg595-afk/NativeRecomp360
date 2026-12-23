#include "nr360/cpu.hpp"

#include <cassert>
#include <cstdint>
#include <vector>

int main() {
    // Guest memory is big-endian.
    // addi r3,r0,7; addi r4,r3,5; stw r4,0x40(r0); lwz r5,0x40(r0)
    // ori r6,r5,0x1200; oris r7,r6,1; xori r8,r7,0x00ff; xoris r9,r8,1
    std::vector<std::uint8_t> memory(0x100);
    const std::uint32_t program[] = {
        0x38600007u, 0x38830005u, 0x90800040u, 0x80a00040u,
        0x60a61200u, 0x64c70001u, 0x68e800ffu, 0x6d090001u
    };
    for (unsigned i = 0; i < sizeof(program) / sizeof(program[0]); ++i) {
        const auto w = program[i];
        memory[i * 4] = static_cast<std::uint8_t>(w >> 24);
        memory[i * 4 + 1] = static_cast<std::uint8_t>(w >> 16);
        memory[i * 4 + 2] = static_cast<std::uint8_t>(w >> 8);
        memory[i * 4 + 3] = static_cast<std::uint8_t>(w);
    }

    nr360::CpuState state{};
    nr360::Interpreter interpreter(memory);
    for (unsigned i = 0; i < 8; ++i) interpreter.step(state);

    assert(state.gpr[3] == 7);
    assert(state.gpr[4] == 12);
    assert(state.gpr[5] == 12);
    assert(state.gpr[6] == 0x120c);
    assert(state.gpr[7] == 0x0001120c);
    assert(state.gpr[8] == 0x000112f3);
    assert(state.gpr[9] == 0x000012f3);
    assert(state.pc == 32);
}
