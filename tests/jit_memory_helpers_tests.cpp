#include "nr360/jit_memory_helpers.hpp"

#include <cassert>
#include <cstdint>
#include <stdexcept>

int main() {
    nr360::GuestMemory memory(64, 0x1000);
    nr360::CpuState state{};

    memory.write8(0x1010, 0xabu);
    memory.write16(0x1012, 0xcdefu);
    memory.write16(0x1014, 0x8001u);
    memory.write32(0x1018, 0x1234abcdu);

    using nr360::JitMemoryOperation;
    auto access = [&](std::uint32_t address, JitMemoryOperation op,
                      std::uint32_t value = 0, std::uint32_t rt = 0) {
        return nr360::jit_memory_access(&memory, &state, address, value,
                                        static_cast<std::uint32_t>(op), rt);
    };

    assert(access(0x1010, JitMemoryOperation::LoadByteZero, 0, 3) == 0);
    assert(state.gpr[3] == 0xabu);
    assert(access(0x1012, JitMemoryOperation::LoadHalfwordZero, 0, 4) == 0);
    assert(state.gpr[4] == 0xcdefu);
    assert(access(0x1014, JitMemoryOperation::LoadHalfwordAlgebraic, 0, 5) == 0);
    assert(state.gpr[5] == 0xffff8001u);
    assert(access(0x1018, JitMemoryOperation::LoadWordZero, 0, 6) == 0);
    assert(state.gpr[6] == 0x1234abcdu);

    assert(access(0x1020, JitMemoryOperation::StoreByte, 0x1abu) == 0);
    assert(memory.read8(0x1020) == 0xabu);
    assert(access(0x1022, JitMemoryOperation::StoreHalfword, 0xcdef1234u) == 0);
    assert(memory.read16(0x1022) == 0x1234u);
    assert(access(0x1024, JitMemoryOperation::StoreWord, 0x89abcdefu) == 0);
    assert(memory.read32(0x1024) == 0x89abcdefu);

    state.gpr[7] = 0xfeedfaceu;
    assert(access(0x103fu, JitMemoryOperation::LoadWordZero, 0, 7) == 1);
    bool bounds_fault = false;
    try {
        nr360::rethrow_jit_memory_fault();
    } catch (const std::out_of_range&) {
        bounds_fault = true;
    }
    assert(bounds_fault);
    assert(state.gpr[7] == 0xfeedfaceu);

    assert(access(0x1011, JitMemoryOperation::LoadHalfwordZero, 0, 7) == 1);
    bool alignment_fault = false;
    try {
        nr360::rethrow_jit_memory_fault();
    } catch (const std::out_of_range&) {
        alignment_fault = true;
    }
    assert(alignment_fault);
    assert(state.gpr[7] == 0xfeedfaceu);

    assert(access(0x1010, JitMemoryOperation::LoadByteZero, 0, 32) == 1);
    bool register_fault = false;
    try {
        nr360::rethrow_jit_memory_fault();
    } catch (const std::out_of_range&) {
        register_fault = true;
    }
    assert(register_fault);

    assert(access(0x1010, static_cast<JitMemoryOperation>(99)) == 1);
    bool operation_fault = false;
    try {
        nr360::rethrow_jit_memory_fault();
    } catch (const std::invalid_argument&) {
        operation_fault = true;
    }
    assert(operation_fault);

    nr360::clear_jit_memory_fault();
    return 0;
}
