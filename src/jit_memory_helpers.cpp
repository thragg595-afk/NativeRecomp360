#include "nr360/jit_memory_helpers.hpp"

#include <exception>
#include <stdexcept>

namespace nr360 {
namespace {
thread_local std::exception_ptr pending_memory_fault;
}

extern "C" std::uint32_t jit_memory_access(
    GuestMemory* memory, CpuState* state, std::uint32_t address,
    std::uint32_t value, std::uint32_t operation,
    std::uint32_t target_register) noexcept {
    try {
        if (memory == nullptr || state == nullptr)
            throw std::invalid_argument("JIT memory helper received a null context");

        const auto op = static_cast<JitMemoryOperation>(operation);
        switch (op) {
        case JitMemoryOperation::LoadByteZero:
            if (target_register >= state->gpr.size())
                throw std::out_of_range("JIT load target register is invalid");
            state->gpr[target_register] = memory->read8(address);
            break;
        case JitMemoryOperation::LoadHalfwordZero:
            if (target_register >= state->gpr.size())
                throw std::out_of_range("JIT load target register is invalid");
            state->gpr[target_register] = memory->read16(address);
            break;
        case JitMemoryOperation::LoadHalfwordAlgebraic:
            if (target_register >= state->gpr.size())
                throw std::out_of_range("JIT load target register is invalid");
            {
                const auto halfword = static_cast<std::uint32_t>(memory->read16(address));
                state->gpr[target_register] =
                    (halfword & 0x8000u) != 0 ? (halfword | 0xffff0000u) : halfword;
            }
            break;
        case JitMemoryOperation::LoadWordZero:
            if (target_register >= state->gpr.size())
                throw std::out_of_range("JIT load target register is invalid");
            state->gpr[target_register] = memory->read32(address);
            break;
        case JitMemoryOperation::StoreByte:
            memory->write8(address, static_cast<std::uint8_t>(value));
            break;
        case JitMemoryOperation::StoreHalfword:
            memory->write16(address, static_cast<std::uint16_t>(value));
            break;
        case JitMemoryOperation::StoreWord:
            memory->write32(address, value);
            break;
        default:
            throw std::invalid_argument("JIT memory helper received an unknown operation");
        }
        return 0;
    } catch (...) {
        pending_memory_fault = std::current_exception();
        return 1;
    }
}

void clear_jit_memory_fault() noexcept {
    pending_memory_fault = nullptr;
}

void rethrow_jit_memory_fault() {
    if (!pending_memory_fault) return;
    auto fault = pending_memory_fault;
    pending_memory_fault = nullptr;
    std::rethrow_exception(fault);
}

} // namespace nr360
