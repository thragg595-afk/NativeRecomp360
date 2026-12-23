#pragma once

#include <cstdint>
#include <string>

namespace nr360 {

enum class Op {
    AddImmediate,
    AddImmediateShifted,
    OrImmediate,
    Branch,
    Unsupported
};

struct Instruction {
    Op op{Op::Unsupported};
    std::uint8_t rt{};
    std::uint8_t ra{};
    std::int16_t immediate{};
    std::uint32_t branch_target{};
    bool absolute{};
    bool link{};
    std::uint32_t raw{};
};

Instruction decode_ppc(std::uint32_t word);
std::string describe(const Instruction& instruction);

} // namespace nr360
