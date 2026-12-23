#pragma once

#include "nr360/ppc_decoder.hpp"

#include <string>

namespace nr360 {

// Emits readable AArch64 assembly for the currently supported integer subset.
// This is an assembly backend prototype, not a binary code generator.
std::string emit_arm64(const Instruction& instruction);

} // namespace nr360
