#pragma once

#include <cstdint>
#include <vector>

namespace nr360 {

// Encodes the explicitly supported PowerPC integer subset as AArch64 machine
// code. Guest GPRs are addressed through x19; x20 points to the CpuState containing special registers.
// This is a block translator, not a complete Xbox 360 JIT.
class PpcToArm64 {
public:
    std::vector<std::uint8_t> compile_block(
        const std::vector<std::uint32_t>& ppc_words,
        std::uint32_t guest_start_address,
        bool force_branch_exit = false) const;
};

} // namespace nr360
