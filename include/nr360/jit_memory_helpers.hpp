#pragma once

#include "nr360/cpu.hpp"
#include "nr360/guest_memory.hpp"

#include <cstdint>

namespace nr360 {

enum class JitMemoryOperation : std::uint32_t {
    LoadByteZero = 0,
    LoadHalfwordZero,
    LoadHalfwordAlgebraic,
    LoadWordZero,
    StoreByte,
    StoreHalfword,
    StoreWord
};

// C-ABI entry point for generated AArch64 code. Returns zero on success and
// one on failure. C++ exceptions are captured and must be rethrown by the
// native wrapper after the generated block returns.
extern "C" std::uint32_t jit_memory_access(
    GuestMemory* memory, CpuState* state, std::uint32_t address,
    std::uint32_t value, std::uint32_t operation,
    std::uint32_t target_register) noexcept;

void clear_jit_memory_fault() noexcept;
void rethrow_jit_memory_fault();

} // namespace nr360
