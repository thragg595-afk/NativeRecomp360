#include "nr360/dynamic_recompiler.hpp"

#include <cassert>
#include <stdexcept>
#include <vector>

int main() {
    nr360::DynamicRecompiler recompiler;
    assert(recompiler.cached_blocks() == 0);
    recompiler.clear_cache();
    assert(recompiler.cached_blocks() == 0);

#if !defined(__aarch64__) && !defined(_M_ARM64)
    nr360::CpuState state{};
    bool rejected = false;
    try {
        recompiler.execute_block(state, 0x1000u, {0x38600001u});
    } catch (const std::runtime_error&) {
        rejected = true;
    }
    assert(rejected);
    assert(recompiler.cached_blocks() == 0);
#endif
    return 0;
}
