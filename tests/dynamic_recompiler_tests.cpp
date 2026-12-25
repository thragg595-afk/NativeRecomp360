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
    nr360::GuestMemory memory(64, 0x1000u);
    bool run_rejected = false;
    try {
        (void)recompiler.run(state, memory, 4);
    } catch (const std::runtime_error&) {
        run_rejected = true;
    }
    assert(run_rejected);
#endif

#if defined(__aarch64__) || defined(_M_ARM64)
    nr360::GuestMemory memory(64, 0x1000u);
    memory.write8(0x1010u, 0xabu);
    memory.write16(0x1012u, 0xcdefu);
    memory.write16(0x1014u, 0x8001u);
    memory.write32(0x1018u, 0x1234abcdu);

    nr360::CpuState memory_state{};
    const std::vector<std::uint32_t> memory_program{
        (14u << 26) | (3u << 21) | 0x1010u, // addi r3,0,0x1010
        (34u << 26) | (4u << 21) | (3u << 16), // lbz r4,0(r3)
        (40u << 26) | (5u << 21) | (3u << 16) | 2u, // lhz r5,2(r3)
        (42u << 26) | (6u << 21) | (3u << 16) | 4u, // lha r6,4(r3)
        (32u << 26) | (7u << 21) | (3u << 16) | 8u, // lwz r7,8(r3)
        (38u << 26) | (4u << 21) | (3u << 16) | 16u, // stb r4,16(r3)
        (44u << 26) | (5u << 21) | (3u << 16) | 18u, // sth r5,18(r3)
        (36u << 26) | (7u << 21) | (3u << 16) | 20u // stw r7,20(r3)
    };
    recompiler.execute_block(memory_state, memory, 0x2000u, memory_program);
    assert(memory_state.gpr[4] == 0xabu);
    assert(memory_state.gpr[5] == 0xcdefu);
    assert(memory_state.gpr[6] == 0xffff8001u);
    assert(memory_state.gpr[7] == 0x1234abcdu);
    assert(memory.read8(0x1020u) == 0xabu);
    assert(memory.read16(0x1022u) == 0xcdefu);
    assert(memory.read32(0x1024u) == 0x1234abcdu);
    assert(memory_state.pc == 0x2020u);

    bool jit_memory_fault = false;
    try {
        recompiler.execute_block(memory_state, memory, 0x3000u, {
            (32u << 26) | (8u << 21) | (3u << 16) | 64u // lwz r8,64(r3)
        });
    } catch (const std::out_of_range&) {
        jit_memory_fault = true;
    }
    assert(jit_memory_fault);
    assert(memory_state.pc == 0x3000u);

    // Dispatcher execution fetches from guest memory and observes stop PC.
    nr360::GuestMemory program_memory(256, 0x4000u);
    program_memory.write32(0x4000u, (14u << 26) | (3u << 21) | 5u); // addi r3,0,5
    program_memory.write32(0x4004u, 0x48000008u); // b 0x400c
    program_memory.write32(0x4008u, (14u << 26) | (4u << 21) | 99u); // skipped
    program_memory.write32(0x400cu, (14u << 26) | (5u << 21) | 7u); // addi r5,0,7
    nr360::CpuState run_state{};
    run_state.pc = 0x4000u;
    assert(recompiler.run(run_state, program_memory, 8, 0x4010u) == 3u);
    assert(run_state.gpr[3] == 5u);
    assert(run_state.gpr[4] == 0u);
    assert(run_state.gpr[5] == 7u);
    assert(run_state.pc == 0x4010u);

    // Straight-line instructions are translated and cached as one dispatch
    // block, while the instruction budget still stops at the requested PC.
    program_memory.write32(0x4090u, (14u << 26) | (10u << 21) | 1u);
    program_memory.write32(0x4094u, (14u << 26) | (11u << 21) | 2u);
    program_memory.write32(0x4098u, (14u << 26) | (12u << 21) | 3u);
    run_state = {};
    run_state.pc = 0x4090u;
    recompiler.clear_cache();
    assert(recompiler.run(run_state, program_memory, 2, 0x4098u) == 2u);
    assert(run_state.gpr[10] == 1u && run_state.gpr[11] == 2u);
    assert(run_state.gpr[12] == 0u && run_state.pc == 0x4098u);
    assert(recompiler.cached_blocks() == 1u);
    assert(recompiler.run(run_state, program_memory, 1) == 1u);
    assert(run_state.gpr[12] == 3u && run_state.pc == 0x409cu);

    // A branch terminates a straight-line block; the following dispatch
    // resumes at its target without executing the skipped fallthrough.
    program_memory.write32(0x40a0u, (14u << 26) | (13u << 21) | 4u);
    program_memory.write32(0x40a4u, (14u << 26) | (14u << 21) | 5u);
    program_memory.write32(0x40a8u, 0x48000008u); // b 0x40b0
    program_memory.write32(0x40acu, (14u << 26) | (15u << 21) | 99u);
    program_memory.write32(0x40b0u, (14u << 26) | (16u << 21) | 6u);
    run_state = {};
    run_state.pc = 0x40a0u;
    recompiler.clear_cache();
    assert(recompiler.run(run_state, program_memory, 4) == 4u);
    assert(run_state.gpr[13] == 4u && run_state.gpr[14] == 5u);
    assert(run_state.gpr[15] == 0u && run_state.gpr[16] == 6u);
    assert(run_state.pc == 0x40b4u);
    assert(recompiler.cached_blocks() == 3u);

    // A lookahead fetch fault must not prevent earlier valid instructions
    // from executing before the next dispatch reports the fault.
    nr360::GuestMemory edge_memory(4, 0x6000u);
    edge_memory.write32(0x6000u, (14u << 26) | (17u << 21) | 7u);
    run_state = {};
    run_state.pc = 0x6000u;
    bool edge_fetch_fault = false;
    try {
        (void)recompiler.run(run_state, edge_memory, 4);
    } catch (const std::out_of_range&) {
        edge_fetch_fault = true;
    }
    assert(edge_fetch_fault);
    assert(run_state.gpr[17] == 7u && run_state.pc == 0x6004u);

    // A self-branch must consume one budget unit per dispatch, not spin in JIT.
    program_memory.write32(0x4020u, 0x48000000u);
    run_state.pc = 0x4020u;
    assert(recompiler.run(run_state, program_memory, 5) == 5u);
    assert(run_state.pc == 0x4020u);
    // Conditional branch taken when the selected CR bit is set.
    program_memory.write32(0x4040u,
        (16u << 26) | (12u << 21) | 8u | 8u); // bc BO=12, CR0[LT], +8
    program_memory.write32(0x4044u, (14u << 26) | (6u << 21) | 1u);
    program_memory.write32(0x4048u, (14u << 26) | (7u << 21) | 2u);
    run_state = {};
    run_state.pc = 0x4040u;
    run_state.cr = 0x80000000u;
    assert(recompiler.run(run_state, program_memory, 2) == 2u);
    assert(run_state.gpr[6] == 0u && run_state.gpr[7] == 2u);

    // The same branch falls through when its CR predicate is false.
    run_state = {};
    run_state.pc = 0x4040u;
    assert(recompiler.run(run_state, program_memory, 2) == 2u);
    assert(run_state.gpr[6] == 1u && run_state.gpr[7] == 0u);

    // bclr and bcctr publish the indirect destination and resume there.
    program_memory.write32(0x4050u,
        (31u << 26) | (20u << 21) | (16u << 1)); // bclr, unconditional
    program_memory.write32(0x4060u, (14u << 26) | (8u << 21) | 3u);
    run_state = {};
    run_state.pc = 0x4050u;
    run_state.lr = 0x4060u;
    assert(recompiler.run(run_state, program_memory, 2) == 2u);
    assert(run_state.gpr[8] == 3u);

    program_memory.write32(0x4070u,
        (31u << 26) | (20u << 21) | (528u << 1)); // bcctr, unconditional
    program_memory.write32(0x4080u, (14u << 26) | (9u << 21) | 4u);
    run_state = {};
    run_state.pc = 0x4070u;
    run_state.ctr = 0x4080u;
    assert(recompiler.run(run_state, program_memory, 2) == 2u);
    assert(run_state.gpr[9] == 4u);

    bool fetch_fault = false;
    run_state.pc = 0x5000u;
    try {
        (void)recompiler.run(run_state, program_memory, 1);
    } catch (const std::out_of_range&) {
        fetch_fault = true;
    }
    assert(fetch_fault);
    assert(run_state.pc == 0x5000u);
#endif

    return 0;
}
