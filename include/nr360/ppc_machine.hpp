#pragma once

#include "nr360/cpu.hpp"
#include "nr360/guest_memory.hpp"

#include <cstddef>
#include <cstdint>

namespace nr360 {

struct PpcRunResult {
    std::size_t instructions_executed{};
    bool reached_stop_address{};
};

class PpcMachine {
public:
    explicit PpcMachine(GuestMemory& memory) : interpreter_(memory) {}

    // Executes decoded PowerPC instructions until stop_pc or the instruction
    // budget is reached. Unsupported instructions are reported by Interpreter.
    PpcRunResult run(CpuState& state, std::size_t instruction_budget,
                     std::uint32_t stop_pc) const;

private:
    Interpreter interpreter_;
};

} // namespace nr360
