#pragma once

#include "nr360/ppc_decoder.hpp"

#include <string>
#include <vector>

namespace nr360 {

// Emits readable AArch64 assembly for the currently supported integer subset.
// ABI: x19=GPRs, x20=CR, x21=XER, x22=guest memory,
// x23=LR, x24=CTR. This emits assembly text, not machine code.
std::string emit_arm64(const Instruction& instruction);

// Emits a contiguous PPC block. Branch targets must resolve to an instruction
// in this block or an external guest-address symbol; assembler/linker fixups resolve branches.
std::string emit_arm64_block(const std::vector<Instruction>& instructions,
                             std::uint32_t guest_start_address);

} // namespace nr360
