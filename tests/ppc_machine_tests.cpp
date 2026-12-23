#include "nr360/ppc_machine.hpp"

#include <cassert>
#include <stdexcept>
#include <vector>

int main() {
    // addi r3,r0,42; addi r3,r3,1; addi r4,r0,7
    nr360::GuestMemory memory(12, 0x1000u);
    memory.write32(0x1000u, 0x3860002au);
    memory.write32(0x1004u, 0x38630001u);
    memory.write32(0x1008u, 0x38800007u);

    nr360::CpuState state{};
    state.pc = 0x1000u;
    nr360::PpcMachine machine(memory);
    const auto result = machine.run(state, 8, 0x100cu);

    assert(result.instructions_executed == 3);
    assert(result.reached_stop_address);
    assert(state.pc == 0x100cu);
    assert(state.gpr[3] == 43u);
    assert(state.gpr[4] == 7u);
    // The instruction budget can pause execution without losing machine state.
    nr360::CpuState paused{};
    paused.pc = 0x1000u;
    const auto partial = machine.run(paused, 2, 0x100cu);
    assert(partial.instructions_executed == 2);
    assert(!partial.reached_stop_address);
    assert(paused.pc == 0x1008u && paused.gpr[3] == 43u);
    const auto resumed = machine.run(paused, 1, 0x100cu);
    assert(resumed.instructions_executed == 1);
    assert(resumed.reached_stop_address && paused.gpr[4] == 7u);

    // A fault does not count as an executed instruction or advance guest PC.
    nr360::GuestMemory fault_memory(4, 0x2000u);
    fault_memory.write32(0x2000u, (32u << 26) | (3u << 21) | (4u << 16)); // lwz r3,0(r4)
    nr360::CpuState fault_state{};
    fault_state.pc = 0x2000u;
    fault_state.gpr[4] = 0x3000u;
    nr360::PpcMachine fault_machine(fault_memory);
    bool memory_fault = false;
    try {
        (void)fault_machine.run(fault_state, 1, 0x2004u);
    } catch (const std::out_of_range&) {
        memory_fault = true;
    }
    assert(memory_fault && fault_state.pc == 0x2000u && fault_state.gpr[3] == 0u);

    return 0;
}
