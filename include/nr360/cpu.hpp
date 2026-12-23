#pragma once

#include "nr360/ppc_decoder.hpp"
#include "nr360/guest_memory.hpp"

#include <array>
#include <cstdint>
#include <vector>

namespace nr360 {

struct CpuState {
    std::array<std::uint32_t, 32> gpr{};
    std::uint32_t pc{};
    std::uint32_t lr{};
    std::uint32_t ctr{};
    std::uint32_t cr{};
    std::uint32_t xer{};
};

class Interpreter {
public:
    explicit Interpreter(std::vector<std::uint8_t>& memory) : vector_memory_(&memory) {}
    explicit Interpreter(GuestMemory& memory) : guest_memory_(&memory) {}
    void step(CpuState& state) const;

private:
    std::vector<std::uint8_t>* vector_memory_{};
    GuestMemory* guest_memory_{};
};

} // namespace nr360
