#pragma once

#include "nr360/ppc_decoder.hpp"

#include <string>

namespace nr360 {

// Emits readable AArch64 assembly for the currently supported integer subset.
// ABI: x19 points to 32 contiguous 32-bit GPRs; x20 points to the CR word;
// x21 points to the XER word. This is not a binary code generator.
std::string emit_arm64(const Instruction& instruction);

} // namespace nr360
