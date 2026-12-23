#include "nr360/ppc_machine.hpp"

#include <stdexcept>

namespace nr360 {

PpcRunResult PpcMachine::run(CpuState& state, std::size_t instruction_budget,
                             std::uint32_t stop_pc) const {
    PpcRunResult result{};
    while (result.instructions_executed < instruction_budget) {
        if (state.pc == stop_pc) {
            result.reached_stop_address = true;
            return result;
        }
        interpreter_.step(state);
        ++result.instructions_executed;
    }
    result.reached_stop_address = (state.pc == stop_pc);
    return result;
}

} // namespace nr360
