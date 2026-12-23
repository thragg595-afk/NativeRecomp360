#include "nr360/cpu.hpp"

#include <cassert>
#include <cstdint>
#include <stdexcept>
#include <vector>

static std::uint32_t m_form(unsigned rs, unsigned ra, unsigned sh, unsigned mb, unsigned me) {
    return (21u << 26) | (rs << 21) | (ra << 16) | (sh << 11) | (mb << 6) | (me << 1);
}

static std::uint32_t x_form(unsigned rt, unsigned ra, unsigned rb, unsigned xo) {
    return (31u << 26) | (rt << 21) | (ra << 16) | (rb << 11) | (xo << 1);
}

int main() {
    std::vector<std::uint8_t> memory(0x100);
    const std::uint32_t program[] = {
        0x38600007u, 0x38830005u, 0x90800080u, 0x80a00080u,
        0x60a61200u, 0x64c70001u, 0x68e800ffu, 0x6d090001u,
        (7u << 26) | (10u << 21) | (9u << 16) | 2u,
        x_form(11, 10, 3, 235),
        x_form(12, 11, 0, 104),
        x_form(13, 10, 3, 124),
        0x3c601234u, 0x60635678u, m_form(3, 14, 8, 0, 23),
        m_form(3, 15, 4, 28, 3),
        (20u << 26) | (3u << 21) | (16u << 16) | (4u << 11) | (28u << 6) | (3u << 1),
        x_form(17, 18, 0, 922), x_form(19, 20, 0, 954), x_form(21, 22, 0, 26)
    };
    for (unsigned i = 0; i < sizeof(program) / sizeof(program[0]); ++i) {
        const auto w = program[i];
        memory[i * 4] = static_cast<std::uint8_t>(w >> 24);
        memory[i * 4 + 1] = static_cast<std::uint8_t>(w >> 16);
        memory[i * 4 + 2] = static_cast<std::uint8_t>(w >> 8);
        memory[i * 4 + 3] = static_cast<std::uint8_t>(w);
    }

    nr360::CpuState state{};
    state.gpr[16] = 0xaaaaaaaau;
    state.gpr[17] = 0x1234abcdu;
    state.gpr[19] = 0x12345680u;
    state.gpr[21] = 0x00001000u;
    nr360::Interpreter interpreter(memory);
    for (unsigned i = 0; i < sizeof(program) / sizeof(program[0]); ++i)
        interpreter.step(state);

    assert(state.gpr[4] == 12);
    assert(state.gpr[5] == 12);
    assert(state.gpr[6] == 0x120c);
    assert(state.gpr[7] == 0x0001120c);
    assert(state.gpr[8] == 0x000112f3);
    assert(state.gpr[9] == 0x000012f3);
    assert(state.gpr[10] == 0xfffffff8u);
    assert(state.gpr[11] == 0x0001094a);
    assert(state.gpr[12] == 0xfffef6b6);
    assert(state.gpr[13] == 0u);
    assert(state.gpr[3] == 0x12345678);
    assert(state.gpr[14] == 0x34567800);
    assert(state.gpr[15] == 0x20000001);
    assert(state.gpr[16] == 0x2aaaaaa1);
    assert(state.gpr[18] == 0xffffabcdu);
    assert(state.gpr[20] == 0xffffff80u);
    assert(state.gpr[22] == 19u);
    assert(state.pc == sizeof(program));

    // Faulting instructions must leave PC at the faulting instruction.
    {
        nr360::GuestMemory fault_memory(8);
        fault_memory.write32(0, (32u << 26) | (3u << 21) | (4u << 16)); // lwz r3,0(r4)
        nr360::CpuState fault_state{};
        fault_state.gpr[4] = 8u;
        nr360::Interpreter fault_interpreter(fault_memory);
        bool faulted = false;
        try { fault_interpreter.step(fault_state); }
        catch (const std::out_of_range&) { faulted = true; }
        assert(faulted && fault_state.pc == 0u);
    }
    {
        std::vector<std::uint8_t> unsupported_memory(4, 0xffu);
        nr360::CpuState unsupported_state{};
        nr360::Interpreter unsupported_interpreter(unsupported_memory);
        bool rejected = false;
        try { unsupported_interpreter.step(unsupported_state); }
        catch (const std::runtime_error&) { rejected = true; }
        assert(rejected && unsupported_state.pc == 0u);
    }

    // Instruction alignment faults must be identical for vector and GuestMemory backends.
    const auto rejects_unaligned_access = [](std::uint32_t instruction) {
        nr360::GuestMemory guest_memory(64);
        guest_memory.write32(0, instruction);
        nr360::CpuState guest_state{};
        guest_state.gpr[4] = 1; // deliberately misaligned effective address
        nr360::Interpreter guest_interpreter(guest_memory);
        try {
            guest_interpreter.step(guest_state);
        } catch (const std::out_of_range&) {
            return true;
        }
        return false;
    };
    assert(rejects_unaligned_access((32u << 26) | (3u << 21) | (4u << 16))); // lwz
    assert(rejects_unaligned_access((36u << 26) | (3u << 21) | (4u << 16))); // stw
    assert(rejects_unaligned_access((40u << 26) | (3u << 21) | (4u << 16))); // lhz
    assert(rejects_unaligned_access((44u << 26) | (3u << 21) | (4u << 16))); // sth

    std::vector<std::uint8_t> compare_memory(12);
    const std::uint32_t compare_program[] = {
        (11u << 26) | (23u << 16) | 0xffffu, // cmpwi cr0,r23,-1
        (11u << 26) | (23u << 16) | 1u,      // cmpwi cr0,r23,1
        (10u << 26) | (23u << 16) | 1u       // cmplwi cr0,r23,1
    };
    for (unsigned i = 0; i < 3; ++i) {
        const auto w = compare_program[i];
        compare_memory[i * 4] = static_cast<std::uint8_t>(w >> 24);
        compare_memory[i * 4 + 1] = static_cast<std::uint8_t>(w >> 16);
        compare_memory[i * 4 + 2] = static_cast<std::uint8_t>(w >> 8);
        compare_memory[i * 4 + 3] = static_cast<std::uint8_t>(w);
    }
    nr360::CpuState compare_state{};
    compare_state.gpr[23] = 0xffffffffu;
    compare_state.xer = 0x80000000u;
    nr360::Interpreter compare_interpreter(compare_memory);
    compare_interpreter.step(compare_state);
    assert((compare_state.cr >> 28) == 3u); // EQ | XER[SO]
    compare_interpreter.step(compare_state);
    assert((compare_state.cr >> 28) == 9u); // LT | XER[SO]
    compare_interpreter.step(compare_state);
    assert((compare_state.cr >> 28) == 5u); // unsigned GT | XER[SO]

    std::vector<std::uint8_t> and_memory(8);
    const std::uint32_t and_program[] = {
        (28u << 26) | (3u << 21) | (4u << 16) | 0x8000u, // andi. r4,r3,0x8000
        (29u << 26) | (5u << 21) | (6u << 16) | 0x8000u  // andis. r6,r5,0x8000
    };
    for (unsigned i = 0; i < 2; ++i) {
        const auto w = and_program[i];
        and_memory[i * 4] = static_cast<std::uint8_t>(w >> 24);
        and_memory[i * 4 + 1] = static_cast<std::uint8_t>(w >> 16);
        and_memory[i * 4 + 2] = static_cast<std::uint8_t>(w >> 8);
        and_memory[i * 4 + 3] = static_cast<std::uint8_t>(w);
    }
    nr360::CpuState and_state{};
    and_state.gpr[3] = 0xffff8001u;
    and_state.gpr[5] = 0x80000000u;
    and_state.xer = 0x80000000u;
    nr360::Interpreter and_interpreter(and_memory);
    and_interpreter.step(and_state);
    assert(and_state.gpr[4] == 0x8000u);
    assert((and_state.cr >> 28) == 5u); // GT | SO
    and_interpreter.step(and_state);
    assert(and_state.gpr[6] == 0x80000000u);
    assert((and_state.cr >> 28) == 5u); // logical GT | SO

    const auto spr_form = [](unsigned reg, unsigned spr, unsigned xo) {
        return (31u << 26) | (reg << 21) | ((spr & 0x1fu) << 16) |
               ((spr & 0x3e0u) << 6) | (xo << 1);
    };
    std::vector<std::uint8_t> spr_memory(16);
    const std::uint32_t spr_program[] = {
        spr_form(3, 8, 339), spr_form(4, 9, 339),
        spr_form(5, 8, 467), spr_form(6, 9, 467)
    };
    for (unsigned i = 0; i < 4; ++i) {
        const auto w = spr_program[i];
        spr_memory[i * 4] = static_cast<std::uint8_t>(w >> 24);
        spr_memory[i * 4 + 1] = static_cast<std::uint8_t>(w >> 16);
        spr_memory[i * 4 + 2] = static_cast<std::uint8_t>(w >> 8);
        spr_memory[i * 4 + 3] = static_cast<std::uint8_t>(w);
    }
    nr360::CpuState spr_state{};
    spr_state.lr = 0x12345678u;
    spr_state.ctr = 0x87654321u;
    spr_state.gpr[5] = 0xabcdef01u;
    spr_state.gpr[6] = 0x10203040u;
    nr360::Interpreter spr_interpreter(spr_memory);
    for (unsigned i = 0; i < 4; ++i) spr_interpreter.step(spr_state);
    assert(spr_state.gpr[3] == 0x12345678u);
    assert(spr_state.gpr[4] == 0x87654321u);
    assert(spr_state.lr == 0xabcdef01u);
    assert(spr_state.ctr == 0x10203040u);

    const std::uint32_t bc_word = (16u << 26) | (12u << 21) | (2u << 16) | 8u | 1u;
    std::vector<std::uint8_t> branch_memory(16);
    branch_memory[0] = static_cast<std::uint8_t>(bc_word >> 24);
    branch_memory[1] = static_cast<std::uint8_t>(bc_word >> 16);
    branch_memory[2] = static_cast<std::uint8_t>(bc_word >> 8);
    branch_memory[3] = static_cast<std::uint8_t>(bc_word);
    nr360::Interpreter branch_interpreter(branch_memory);

    nr360::CpuState taken{};
    taken.cr = 1u << (31u - 2u);
    branch_interpreter.step(taken);
    assert(taken.pc == 8u && taken.lr == 4u);

    nr360::CpuState not_taken{};
    branch_interpreter.step(not_taken);
    assert(not_taken.pc == 4u && not_taken.lr == 4u);

    const std::uint32_t ctr_bc = (16u << 26) | (16u << 21) | 8u;
    branch_memory[0] = static_cast<std::uint8_t>(ctr_bc >> 24);
    branch_memory[1] = static_cast<std::uint8_t>(ctr_bc >> 16);
    branch_memory[2] = static_cast<std::uint8_t>(ctr_bc >> 8);
    branch_memory[3] = static_cast<std::uint8_t>(ctr_bc);
    nr360::CpuState ctr_taken{};
    ctr_taken.ctr = 2u;
    branch_interpreter.step(ctr_taken);
    assert(ctr_taken.ctr == 1u && ctr_taken.pc == 8u);

    std::vector<std::uint8_t> indexed_memory(0x100);
    const std::uint32_t indexed_program[] = {
        x_form(4, 3, 5, 87), x_form(6, 3, 7, 279), x_form(8, 3, 9, 23),
        x_form(13, 3, 7, 343),
        x_form(4, 3, 10, 215), x_form(6, 3, 11, 407), x_form(8, 3, 12, 151)
    };
    for (unsigned i = 0; i < 7; ++i) {
        const auto w = indexed_program[i];
        indexed_memory[i * 4] = static_cast<std::uint8_t>(w >> 24);
        indexed_memory[i * 4 + 1] = static_cast<std::uint8_t>(w >> 16);
        indexed_memory[i * 4 + 2] = static_cast<std::uint8_t>(w >> 8);
        indexed_memory[i * 4 + 3] = static_cast<std::uint8_t>(w);
    }
    indexed_memory[0x80] = 0xabu;
    indexed_memory[0x82] = 0xcdu; indexed_memory[0x83] = 0xefu;
    indexed_memory[0x84] = 0x12u; indexed_memory[0x85] = 0x34u;
    indexed_memory[0x86] = 0x56u; indexed_memory[0x87] = 0x78u;
    nr360::CpuState indexed_state{};
    indexed_state.gpr[3] = 0x80u;
    indexed_state.gpr[5] = 0; indexed_state.gpr[7] = 2; indexed_state.gpr[9] = 4;
    indexed_state.gpr[10] = 8; indexed_state.gpr[11] = 10; indexed_state.gpr[12] = 12;
    nr360::Interpreter indexed_interpreter(indexed_memory);
    for (unsigned i = 0; i < 7; ++i) indexed_interpreter.step(indexed_state);
    assert(indexed_state.gpr[4] == 0xabu);
    assert(indexed_state.gpr[6] == 0xcdefu);
    assert(indexed_state.gpr[13] == 0xffffcdefu);
    assert(indexed_state.gpr[8] == 0x12345678u);
    assert(indexed_memory[0x88] == 0xabu);
    assert(indexed_memory[0x8a] == 0xcdu && indexed_memory[0x8b] == 0xefu);
    assert(indexed_memory[0x8c] == 0x12u && indexed_memory[0x8f] == 0x78u);

    std::vector<std::uint8_t> record_memory(4);
    const auto add_record_word = x_form(3, 1, 2, 266) | 1u;
    record_memory[0] = static_cast<std::uint8_t>(add_record_word >> 24);
    record_memory[1] = static_cast<std::uint8_t>(add_record_word >> 16);
    record_memory[2] = static_cast<std::uint8_t>(add_record_word >> 8);
    record_memory[3] = static_cast<std::uint8_t>(add_record_word);
    nr360::CpuState record_state{};
    record_state.gpr[1] = 0xffffffffu; record_state.gpr[2] = 1u;
    record_state.xer = 0x80000000u;
    nr360::Interpreter record_interpreter(record_memory);
    record_interpreter.step(record_state);
    assert(record_state.gpr[3] == 0u);
    assert((record_state.cr >> 28) == 3u); // EQ | XER[SO]

    // Indirect branches capture their target before applying LK, and bcctr never decrements CTR.
    const auto branch_x_form = [](unsigned bo, unsigned bi, unsigned xo, bool link = false) {
        return (31u << 26) | (bo << 21) | (bi << 16) | (xo << 1) | (link ? 1u : 0u);
    };
    std::vector<std::uint8_t> indirect_memory(12);
    const std::uint32_t indirect_program[] = {
        branch_x_form(20, 0, 16, true),  // bclrl: unconditional branch to old LR, set LR
        branch_x_form(20, 0, 528, true), // bcctrl: unconditional branch to CTR, set LR
        branch_x_form(12, 2, 16)         // bclr: branch if CR bit 2 is set
    };
    for (unsigned i = 0; i < 3; ++i) {
        const auto w = indirect_program[i];
        indirect_memory[i * 4] = static_cast<std::uint8_t>(w >> 24);
        indirect_memory[i * 4 + 1] = static_cast<std::uint8_t>(w >> 16);
        indirect_memory[i * 4 + 2] = static_cast<std::uint8_t>(w >> 8);
        indirect_memory[i * 4 + 3] = static_cast<std::uint8_t>(w);
    }
    nr360::Interpreter indirect_interpreter(indirect_memory);
    nr360::CpuState bclr_state{};
    bclr_state.lr = 0x80u;
    indirect_interpreter.step(bclr_state);
    assert(bclr_state.pc == 0x80u && bclr_state.lr == 4u);
    nr360::CpuState bcctr_state{};
    bcctr_state.pc = 4u;
    bcctr_state.ctr = 0x90u;
    indirect_interpreter.step(bcctr_state);
    assert(bcctr_state.pc == 0x90u && bcctr_state.ctr == 0x90u && bcctr_state.lr == 8u);
    nr360::CpuState bclr_cond_state{};
    bclr_cond_state.pc = 8u;
    bclr_cond_state.lr = 0x100u;
    bclr_cond_state.cr = 1u << (31u - 2u);
    indirect_interpreter.step(bclr_cond_state);
    assert(bclr_cond_state.pc == 0x100u);

    std::vector<std::uint8_t> invalid_bcctr_memory(4);
    const auto invalid_bcctr = branch_x_form(16, 0, 528);
    invalid_bcctr_memory[0] = static_cast<std::uint8_t>(invalid_bcctr >> 24);
    invalid_bcctr_memory[1] = static_cast<std::uint8_t>(invalid_bcctr >> 16);
    invalid_bcctr_memory[2] = static_cast<std::uint8_t>(invalid_bcctr >> 8);
    invalid_bcctr_memory[3] = static_cast<std::uint8_t>(invalid_bcctr);
    nr360::Interpreter invalid_bcctr_interpreter(invalid_bcctr_memory);
    bool rejected_bcctr = false;
    try { nr360::CpuState s{}; invalid_bcctr_interpreter.step(s); }
    catch (const std::runtime_error&) { rejected_bcctr = true; }
    assert(rejected_bcctr);

    // Register compares update the selected CR fields; mfcr reads CR and
    // mtcrf replaces only the field selected by FXM.
    std::vector<std::uint8_t> cr_memory(16);
    const std::uint32_t cr_program[] = {
        (31u << 26) | (2u << 23) | (3u << 16) | (4u << 11), // cmpw cr2,r3,r4
        (31u << 26) | (3u << 23) | (3u << 16) | (4u << 11) | (32u << 1), // cmplw cr3,r3,r4
        x_form(5, 0, 0, 19), // mfcr r5
        (31u << 26) | (6u << 21) | (0x80u << 12) | (144u << 1) // mtcrf 0x80,r6
    };
    for (unsigned i = 0; i < 4; ++i) {
        const auto w = cr_program[i];
        cr_memory[i * 4] = static_cast<std::uint8_t>(w >> 24);
        cr_memory[i * 4 + 1] = static_cast<std::uint8_t>(w >> 16);
        cr_memory[i * 4 + 2] = static_cast<std::uint8_t>(w >> 8);
        cr_memory[i * 4 + 3] = static_cast<std::uint8_t>(w);
    }
    nr360::CpuState cr_state{};
    cr_state.gpr[3] = 0xffffffffu;
    cr_state.gpr[4] = 1u;
    cr_state.gpr[6] = 0x20000000u;
    cr_state.xer = 0x80000000u;
    nr360::Interpreter cr_interpreter(cr_memory);
    cr_interpreter.step(cr_state);
    assert(((cr_state.cr >> 20) & 0x0fu) == 9u); // CR2: LT | SO
    cr_interpreter.step(cr_state);
    assert(((cr_state.cr >> 16) & 0x0fu) == 5u); // CR3: GT | SO
    cr_interpreter.step(cr_state);
    assert(cr_state.gpr[5] == cr_state.cr);
    cr_interpreter.step(cr_state);
    assert((cr_state.cr >> 28) == 2u); // mtcrf replaced CR0 only
    assert(((cr_state.cr >> 20) & 0x0fu) == 9u);
    assert(((cr_state.cr >> 16) & 0x0fu) == 5u);

    // Interpreter uses the same bounded GuestMemory object for instruction fetch,
    // lwz and stw, including non-zero guest virtual bases.
    nr360::GuestMemory mapped_memory(0x100, 0x1000);
    mapped_memory.write32(0x1000, (32u << 26) | (5u << 21) | (3u << 16)); // lwz r5,0(r3)
    mapped_memory.write32(0x1004, (36u << 26) | (5u << 21) | (3u << 16) | 4u); // stw r5,4(r3)
    mapped_memory.write32(0x1080, 0x1234abcdu);
    nr360::CpuState mapped_state{};
    mapped_state.pc = 0x1000;
    mapped_state.gpr[3] = 0x1080;
    nr360::Interpreter mapped_interpreter(mapped_memory);
    mapped_interpreter.step(mapped_state);
    assert(mapped_state.gpr[5] == 0x1234abcdu);
    mapped_interpreter.step(mapped_state);
    assert(mapped_memory.read32(0x1084) == 0x1234abcdu);
    mapped_memory.write32(0x1010, (34u << 26) | (6u << 21) | (3u << 16)); // lbz r6,0(r3)
    mapped_memory.write32(0x1014, (40u << 26) | (7u << 21) | (3u << 16) | 2u); // lhz r7,2(r3)
    mapped_memory.write32(0x1018, (38u << 26) | (6u << 21) | (3u << 16) | 4u); // stb r6,4(r3)
    mapped_memory.write32(0x101c, (44u << 26) | (7u << 21) | (3u << 16) | 6u); // sth r7,6(r3)
    mapped_memory.write8(0x1090, 0xabu);
    mapped_memory.write16(0x1092, 0xcdefu);
    mapped_state.pc = 0x1010;
    mapped_state.gpr[3] = 0x1090; // point loads/stores at the byte/halfword test data
    mapped_interpreter.step(mapped_state);
    mapped_interpreter.step(mapped_state);
    mapped_interpreter.step(mapped_state);
    mapped_interpreter.step(mapped_state);
    assert(mapped_state.gpr[6] == 0xabu);
    assert(mapped_state.gpr[7] == 0xcdefu);
    assert(mapped_memory.read8(0x1094) == 0xabu);
    assert(mapped_memory.read16(0x1096) == 0xcdefu);

    // subfic computes SIMM - rA and sets CA when the unsigned subtraction has no borrow.
    std::vector<std::uint8_t> subfic_memory(8);
    const std::uint32_t subfic_program[] = {
        (8u << 26) | (3u << 21) | (4u << 16) | 3u,
        (8u << 26) | (5u << 21) | (4u << 16) | 1u
    };
    for (unsigned i = 0; i < 2; ++i) {
        const auto w = subfic_program[i];
        subfic_memory[i * 4] = static_cast<std::uint8_t>(w >> 24);
        subfic_memory[i * 4 + 1] = static_cast<std::uint8_t>(w >> 16);
        subfic_memory[i * 4 + 2] = static_cast<std::uint8_t>(w >> 8);
        subfic_memory[i * 4 + 3] = static_cast<std::uint8_t>(w);
    }
    nr360::CpuState subfic_state{};
    subfic_state.gpr[4] = 2u;
    subfic_state.xer = 0x80000000u;
    nr360::Interpreter subfic_interpreter(subfic_memory);
    subfic_interpreter.step(subfic_state);
    assert(subfic_state.gpr[3] == 1u);
    assert((subfic_state.xer & (1u << 29)) != 0);
    assert((subfic_state.xer & (1u << 31)) != 0);
    subfic_interpreter.step(subfic_state);
    assert(subfic_state.gpr[5] == 0xffffffffu);
    assert((subfic_state.xer & (1u << 29)) == 0);
    assert((subfic_state.xer & (1u << 31)) != 0);

    // addic updates XER[CA]; addic. also records CR0 while preserving XER[SO].
    std::vector<std::uint8_t> carry_memory(8);
    const std::uint32_t carry_program[] = {
        (12u << 26) | (3u << 21) | (4u << 16) | 1u,
        (13u << 26) | (5u << 21) | (6u << 16) | 0xffffu
    };
    for (unsigned i = 0; i < 2; ++i) {
        const auto w = carry_program[i];
        carry_memory[i * 4] = static_cast<std::uint8_t>(w >> 24);
        carry_memory[i * 4 + 1] = static_cast<std::uint8_t>(w >> 16);
        carry_memory[i * 4 + 2] = static_cast<std::uint8_t>(w >> 8);
        carry_memory[i * 4 + 3] = static_cast<std::uint8_t>(w);
    }
    nr360::CpuState carry_state{};
    carry_state.gpr[4] = 0xffffffffu;
    carry_state.gpr[6] = 0u;
    carry_state.xer = 0x80000000u;
    nr360::Interpreter carry_interpreter(carry_memory);
    carry_interpreter.step(carry_state);
    assert(carry_state.gpr[3] == 0u);
    assert((carry_state.xer & (1u << 29)) != 0);
    assert((carry_state.xer & (1u << 31)) != 0);
    carry_interpreter.step(carry_state);
    assert(carry_state.gpr[5] == 0xffffffffu);
    assert((carry_state.xer & (1u << 29)) == 0);
    assert((carry_state.xer & (1u << 31)) != 0);
    assert((carry_state.cr >> 28) == 9u);

    // addze consumes XER[CA], then replaces it with the result carry-out.
    std::vector<std::uint8_t> addze_memory(8);
    const std::uint32_t addze_program[] = { x_form(3, 4, 0, 202), x_form(5, 6, 0, 202) | 1u };
    for (unsigned i = 0; i < 2; ++i) {
        const auto w = addze_program[i];
        addze_memory[i * 4] = static_cast<std::uint8_t>(w >> 24);
        addze_memory[i * 4 + 1] = static_cast<std::uint8_t>(w >> 16);
        addze_memory[i * 4 + 2] = static_cast<std::uint8_t>(w >> 8);
        addze_memory[i * 4 + 3] = static_cast<std::uint8_t>(w);
    }
    nr360::CpuState addze_state{};
    addze_state.gpr[4] = 0xffffffffu;
    addze_state.gpr[6] = 0u;
    addze_state.xer = (1u << 31) | (1u << 29);
    nr360::Interpreter addze_interpreter(addze_memory);
    addze_interpreter.step(addze_state);
    assert(addze_state.gpr[3] == 0u);
    assert((addze_state.xer & (1u << 29)) != 0);
    assert((addze_state.xer & (1u << 31)) != 0);
    addze_interpreter.step(addze_state);
    assert(addze_state.gpr[5] == 1u);
    assert((addze_state.xer & (1u << 29)) == 0);
    assert((addze_state.xer & (1u << 31)) != 0);
    assert((addze_state.cr >> 28) == 5u);

    // addme computes rA - 1 + CA and sets CA on unsigned carry-out.
    std::vector<std::uint8_t> addme_memory(8);
    const std::uint32_t addme_program[] = { x_form(3, 4, 0, 234), x_form(5, 6, 0, 234) | 1u };
    for (unsigned i = 0; i < 2; ++i) {
        const auto w = addme_program[i];
        addme_memory[i * 4] = static_cast<std::uint8_t>(w >> 24);
        addme_memory[i * 4 + 1] = static_cast<std::uint8_t>(w >> 16);
        addme_memory[i * 4 + 2] = static_cast<std::uint8_t>(w >> 8);
        addme_memory[i * 4 + 3] = static_cast<std::uint8_t>(w);
    }
    nr360::CpuState addme_state{};
    addme_state.gpr[4] = 0u;
    addme_state.gpr[6] = 0xffffffffu;
    addme_state.xer = (1u << 31);
    nr360::Interpreter addme_interpreter(addme_memory);
    addme_interpreter.step(addme_state);
    assert(addme_state.gpr[3] == 0xffffffffu);
    assert((addme_state.xer & (1u << 29)) == 0);
    addme_state.xer |= (1u << 29);
    addme_interpreter.step(addme_state);
    assert(addme_state.gpr[5] == 0xffffffffu);
    assert((addme_state.xer & (1u << 29)) != 0);
    assert((addme_state.xer & (1u << 31)) != 0);
    assert((addme_state.cr >> 28) == 9u);

    // Register carry arithmetic checks result, CA, Rc/CR0 and SO preservation.
    std::vector<std::uint8_t> register_carry_memory(8u * 4u);
    const std::uint32_t register_carry_program[] = {
        x_form(3, 4, 5, 10),             // addc r3,r4,r5
        x_form(6, 7, 8, 138) | 1u,       // adde. r6,r7,r8
        x_form(9, 10, 11, 8),            // subfc r9,r10,r11
        x_form(12, 13, 14, 136),         // subfe r12,r13,r14
        x_form(15, 16, 17, 136),         // subfe r15,r16,r17
        x_form(18, 19, 20, 136),         // subfe r18,r19,r20
        x_form(21, 22, 23, 10) | 1u,     // addc. r21,r22,r23
        x_form(24, 25, 26, 138)          // adde r24,r25,r26
    };
    for (unsigned i = 0; i < 8; ++i) {
        const auto w = register_carry_program[i];
        register_carry_memory[i * 4] = static_cast<std::uint8_t>(w >> 24);
        register_carry_memory[i * 4 + 1] = static_cast<std::uint8_t>(w >> 16);
        register_carry_memory[i * 4 + 2] = static_cast<std::uint8_t>(w >> 8);
        register_carry_memory[i * 4 + 3] = static_cast<std::uint8_t>(w);
    }
    nr360::CpuState register_carry_state{};
    register_carry_state.gpr[4] = 0xffffffffu;
    register_carry_state.gpr[5] = 1u;          // addc wraps and sets CA
    register_carry_state.gpr[7] = 0xffffffffu;
    register_carry_state.gpr[8] = 0u;          // adde consumes CA=1, wraps
    register_carry_state.gpr[10] = 2u;
    register_carry_state.gpr[11] = 1u;         // subfc: 1 - 2, borrow
    register_carry_state.gpr[13] = 2u;
    register_carry_state.gpr[14] = 1u;         // subfe with CA=0: 1 - 2 - 1
    register_carry_state.gpr[16] = 2u;
    register_carry_state.gpr[17] = 2u;         // subfe with CA=0: equal operands
    register_carry_state.gpr[19] = 2u;
    register_carry_state.gpr[20] = 2u;         // subfe with CA=0 after prior CA=0
    register_carry_state.gpr[22] = 0u;
    register_carry_state.gpr[23] = 0u;         // addc. records EQ
    register_carry_state.gpr[25] = 0xffffffffu;
    register_carry_state.gpr[26] = 0u;         // adde consumes CA=0
    register_carry_state.xer = 1u << 31;       // SO must survive every operation
    nr360::Interpreter register_carry_interpreter(register_carry_memory);
    for (unsigned i = 0; i < 8; ++i) register_carry_interpreter.step(register_carry_state);
    assert(register_carry_state.gpr[3] == 0u);
    assert(register_carry_state.gpr[6] == 0u);
    assert(register_carry_state.gpr[9] == 0xffffffffu);
    assert(register_carry_state.gpr[12] == 0xfffffffeu);
    assert(register_carry_state.gpr[15] == 0xffffffffu);
    assert(register_carry_state.gpr[18] == 0xffffffffu);
    assert(register_carry_state.gpr[21] == 0u);
    assert(register_carry_state.gpr[24] == 0xffffffffu);
    assert((register_carry_state.xer & (1u << 29)) == 0u);
    assert((register_carry_state.xer & (1u << 31)) != 0u);
    assert((register_carry_state.cr >> 28) == 3u); // EQ | SO from addc.

    // addo sets OV and sticky SO on signed overflow; a later non-overflowing
    // addo clears OV but leaves SO set.
    std::vector<std::uint8_t> overflow_memory(8);
    const std::uint32_t overflow_program[] = {
        x_form(3, 4, 5, 266 | 512) | 1u,
        x_form(6, 7, 8, 266 | 512) | 1u
    };
    for (unsigned i = 0; i < 2; ++i) {
        const auto w = overflow_program[i];
        overflow_memory[i * 4] = static_cast<std::uint8_t>(w >> 24);
        overflow_memory[i * 4 + 1] = static_cast<std::uint8_t>(w >> 16);
        overflow_memory[i * 4 + 2] = static_cast<std::uint8_t>(w >> 8);
        overflow_memory[i * 4 + 3] = static_cast<std::uint8_t>(w);
    }
    nr360::CpuState overflow_state{};
    overflow_state.gpr[4] = 0x7fffffffu; overflow_state.gpr[5] = 1u;
    overflow_state.gpr[7] = 1u; overflow_state.gpr[8] = 1u;
    nr360::Interpreter overflow_interpreter(overflow_memory);
    overflow_interpreter.step(overflow_state);
    assert(overflow_state.gpr[3] == 0x80000000u);
    assert((overflow_state.xer & (1u << 30)) != 0u);
    assert((overflow_state.xer & (1u << 31)) != 0u);
    assert((overflow_state.cr >> 28) == 9u); // LT | SO
    overflow_interpreter.step(overflow_state);
    assert(overflow_state.gpr[6] == 2u);
    assert((overflow_state.xer & (1u << 30)) == 0u);
    assert((overflow_state.xer & (1u << 31)) != 0u);
    assert((overflow_state.cr >> 28) == 5u); // GT | sticky SO

    // OE is also honored by register carry arithmetic in the interpreter.
    std::vector<std::uint8_t> carry_overflow_memory(4);
    const auto addco = x_form(3, 4, 5, 10 | 512);
    carry_overflow_memory[0] = static_cast<std::uint8_t>(addco >> 24);
    carry_overflow_memory[1] = static_cast<std::uint8_t>(addco >> 16);
    carry_overflow_memory[2] = static_cast<std::uint8_t>(addco >> 8);
    carry_overflow_memory[3] = static_cast<std::uint8_t>(addco);
    nr360::CpuState carry_overflow_state{};
    carry_overflow_state.gpr[4] = 0x7fffffffu;
    carry_overflow_state.gpr[5] = 1u;
    nr360::Interpreter carry_overflow_interpreter(carry_overflow_memory);
    carry_overflow_interpreter.step(carry_overflow_state);
    assert(carry_overflow_state.gpr[3] == 0x80000000u);
    assert((carry_overflow_state.xer & (1u << 30)) != 0u);
    assert((carry_overflow_state.xer & (1u << 31)) != 0u);

    std::vector<std::uint8_t> subfo_memory(4);
    const auto subfo = x_form(3, 4, 5, 40 | 512);
    subfo_memory[0] = static_cast<std::uint8_t>(subfo >> 24);
    subfo_memory[1] = static_cast<std::uint8_t>(subfo >> 16);
    subfo_memory[2] = static_cast<std::uint8_t>(subfo >> 8);
    subfo_memory[3] = static_cast<std::uint8_t>(subfo);
    nr360::CpuState subfo_state{};
    subfo_state.gpr[4] = 1u;
    subfo_state.gpr[5] = 0x80000000u;
    nr360::Interpreter subfo_interpreter(subfo_memory);
    subfo_interpreter.step(subfo_state);
    assert(subfo_state.gpr[3] == 0x7fffffffu);
    assert((subfo_state.xer & (1u << 30)) != 0u);
    assert((subfo_state.xer & (1u << 31)) != 0u);

    // The interpreter executes the rotate-register, shift and remaining
    // logical X-form families, including their Rc updates.
    std::vector<std::uint8_t> extended_integer_memory(8u * 4u);
    const std::uint32_t extended_integer_program[] = {
        (20u << 26) | (3u << 21) | (4u << 16) | (4u << 11) |
            (28u << 6) | (3u << 1) | 1u, // rlwimi.
        (23u << 26) | (3u << 21) | (5u << 16) | (6u << 11) |
            (0u << 6) | (31u << 1) | 1u, // rlwnm.
        x_form(3, 7, 8, 24) | 1u,  // slw.
        x_form(3, 9, 10, 536) | 1u, // srw.
        x_form(11, 12, 16, 284) | 1u, // eqv.
        x_form(11, 13, 16, 476) | 1u, // nand.
        x_form(11, 14, 16, 60) | 1u,  // andc.
        x_form(11, 15, 16, 412) | 1u  // orc.
    };
    for (unsigned i = 0; i < 8; ++i) {
        const auto w = extended_integer_program[i];
        extended_integer_memory[i * 4] = static_cast<std::uint8_t>(w >> 24);
        extended_integer_memory[i * 4 + 1] = static_cast<std::uint8_t>(w >> 16);
        extended_integer_memory[i * 4 + 2] = static_cast<std::uint8_t>(w >> 8);
        extended_integer_memory[i * 4 + 3] = static_cast<std::uint8_t>(w);
    }
    nr360::CpuState extended_integer_state{};
    extended_integer_state.gpr[3] = 0x12345679u;
    extended_integer_state.gpr[4] = 0xaaaaaaaau;
    extended_integer_state.gpr[5] = 0u;
    extended_integer_state.gpr[6] = 4u;
    extended_integer_state.gpr[7] = 1u;
    extended_integer_state.gpr[8] = 31u;
    extended_integer_state.gpr[9] = 0xffffffffu;
    extended_integer_state.gpr[10] = 32u;
    extended_integer_state.gpr[11] = 0x0f0f00ffu;
    extended_integer_state.gpr[12] = 0x33333333u;
    extended_integer_state.gpr[13] = 0x33333333u;
    extended_integer_state.gpr[14] = 0x33333333u;
    extended_integer_state.gpr[15] = 0x33333333u;
    extended_integer_state.gpr[16] = 0x33333333u;
    extended_integer_state.xer = 1u << 31;
    nr360::Interpreter extended_integer_interpreter(extended_integer_memory);
    extended_integer_interpreter.step(extended_integer_state);
    assert(extended_integer_state.gpr[4] == 0x2aaaaaa1u);
    assert((extended_integer_state.cr >> 28) == 5u); // GT | SO
    extended_integer_interpreter.step(extended_integer_state);
    assert(extended_integer_state.gpr[5] == 0x23456791u);
    extended_integer_interpreter.step(extended_integer_state);
    assert(extended_integer_state.gpr[7] == 0x80000000u);
    extended_integer_interpreter.step(extended_integer_state);
    assert(extended_integer_state.gpr[9] == 0u);
    assert((extended_integer_state.cr >> 28) == 3u); // EQ | SO
    extended_integer_interpreter.step(extended_integer_state);
    assert(extended_integer_state.gpr[12] == ~(0x0f0f00ffu ^ 0x33333333u));
    extended_integer_interpreter.step(extended_integer_state);
    assert(extended_integer_state.gpr[13] == ~(0x0f0f00ffu & 0x33333333u));
    extended_integer_interpreter.step(extended_integer_state);
    assert(extended_integer_state.gpr[14] == (0x0f0f00ffu & ~0x33333333u));
    extended_integer_interpreter.step(extended_integer_state);
    assert(extended_integer_state.gpr[15] == (0x0f0f00ffu | ~0x33333333u));
    assert((extended_integer_state.cr >> 28) ==
           (((extended_integer_state.gpr[15] == 0u) ? 2u :
             ((extended_integer_state.gpr[15] & 0x80000000u) ? 8u : 4u)) | 1u));


    // OE overflow checks must use original source operands when RT aliases RA.
    std::vector<std::uint8_t> aliased_overflow_memory(3u * 4u);
    const std::uint32_t aliased_overflow_program[] = {
        x_form(3, 3, 5, 138 | 512), // addeo r3,r3,r5
        x_form(4, 4, 0, 202 | 512), // addzeo r4,r4
        x_form(6, 6, 0, 234 | 512)  // addmeo r6,r6
    };
    for (unsigned i = 0; i < 3; ++i) {
        const auto w = aliased_overflow_program[i];
        aliased_overflow_memory[i * 4] = static_cast<std::uint8_t>(w >> 24);
        aliased_overflow_memory[i * 4 + 1] = static_cast<std::uint8_t>(w >> 16);
        aliased_overflow_memory[i * 4 + 2] = static_cast<std::uint8_t>(w >> 8);
        aliased_overflow_memory[i * 4 + 3] = static_cast<std::uint8_t>(w);
    }
    nr360::Interpreter aliased_overflow_interpreter(aliased_overflow_memory);
    nr360::CpuState addeo_alias_state{};
    addeo_alias_state.pc = 0u;
    addeo_alias_state.gpr[3] = 0x7fffffffu;
    addeo_alias_state.gpr[5] = 0u;
    addeo_alias_state.xer = 1u << 29;
    aliased_overflow_interpreter.step(addeo_alias_state);
    assert(addeo_alias_state.gpr[3] == 0x80000000u);
    assert((addeo_alias_state.xer & (1u << 30)) != 0u);
    assert((addeo_alias_state.xer & (1u << 31)) != 0u);

    nr360::CpuState addzeo_alias_state{};
    addzeo_alias_state.pc = 4u;
    addzeo_alias_state.gpr[4] = 0x7fffffffu;
    addzeo_alias_state.xer = 1u << 29;
    aliased_overflow_interpreter.step(addzeo_alias_state);
    assert(addzeo_alias_state.gpr[4] == 0x80000000u);
    assert((addzeo_alias_state.xer & (1u << 30)) != 0u);
    assert((addzeo_alias_state.xer & (1u << 31)) != 0u);

    nr360::CpuState addmeo_alias_state{};
    addmeo_alias_state.pc = 8u;
    addmeo_alias_state.gpr[6] = 0x80000000u;
    aliased_overflow_interpreter.step(addmeo_alias_state);
    assert(addmeo_alias_state.gpr[6] == 0x7fffffffu);
    assert((addmeo_alias_state.xer & (1u << 30)) != 0u);
    assert((addmeo_alias_state.xer & (1u << 31)) != 0u);

}
