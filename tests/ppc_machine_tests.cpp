#include "nr360/ppc_machine.hpp"

#include <cassert>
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
    return 0;
}
