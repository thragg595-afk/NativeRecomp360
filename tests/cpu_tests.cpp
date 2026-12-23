#include "nr360/cpu.hpp"

#include <cassert>
#include <cstdint>
#include <vector>

static std::uint32_t x_form(unsigned rt, unsigned ra, unsigned rb, unsigned xo) {
    return (31u << 26) | (rt << 21) | (ra << 16) | (rb << 11) | (xo << 1);
}

int main() {
    std::vector<std::uint8_t> memory(0x100);
    const std::uint32_t program[] = {
        0x38600007u, 0x38830005u, 0x90800040u, 0x80a00040u,
        0x60a61200u, 0x64c70001u, 0x68e800ffu, 0x6d090001u,
        (7u << 26) | (10u << 21) | (9u << 16) | 2u,
        x_form(11, 10, 3, 235),
        x_form(12, 11, 0, 104),
        x_form(13, 10, 3, 124)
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
    for (unsigned i = 0; i < sizeof(program) / sizeof(program[0]); ++i)
        interpreter.step(state);

    assert(state.gpr[3] == 7);
    assert(state.gpr[4] == 12);
    assert(state.gpr[5] == 12);
    assert(state.gpr[6] == 0x120c);
    assert(state.gpr[7] == 0x0001120c);
    assert(state.gpr[8] == 0x000112f3);
    assert(state.gpr[9] == 0x000012f3);
    assert(state.gpr[10] == 0x000025e6);
    assert(state.gpr[11] == 0x0001094a);
    assert(state.gpr[12] == 0xfffef6b6);
    assert(state.gpr[13] == 0xffffda18);
    assert(state.pc == sizeof(program) * 4);
}
