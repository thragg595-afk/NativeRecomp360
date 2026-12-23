#include "nr360/ppc_to_arm64.hpp"
#include "nr360/cpu.hpp"

#include <cassert>
#include <cstddef>
#include <cstdint>
#include <stdexcept>
#include <vector>

static std::uint32_t word_at(const std::vector<std::uint8_t>& bytes, std::size_t index) {
    const auto offset = index * 4;
    return static_cast<std::uint32_t>(bytes[offset]) |
           (static_cast<std::uint32_t>(bytes[offset + 1]) << 8) |
           (static_cast<std::uint32_t>(bytes[offset + 2]) << 16) |
           (static_cast<std::uint32_t>(bytes[offset + 3]) << 24);
}

int main() {
    nr360::PpcToArm64 compiler;

    // addi r3, r0, 1: decode -> translate -> ARM64 machine bytes.
    const auto addi = compiler.compile_block({0x38600001u}, 0x1000);
    assert(addi.size() == 8u * 4u);
    assert(word_at(addi, 0) == 0x52800009u); // movz w9, #0
    assert(word_at(addi, 3) == 0x0b0a012bu); // add w11, w9, w10
    assert(word_at(addi, 4) == 0xb9000e6bu); // str w11, [x19, #12]

    // A PowerPC branch back to the first guest instruction is relocated to
    // the corresponding native instruction index, not guest byte offset.
    const auto loop = compiler.compile_block(
        {0x38600001u, 0x4bfffffcu}, 0x2000);
    assert(loop.size() == 9u * 4u);
    assert(word_at(loop, 5) == 0x17fffffbu); // b -20 bytes

    // Register arithmetic and immediate logical instructions use the same
    // guest GPR storage convention.
    const auto arithmetic = compiler.compile_block(
        {0x7c642a14u, 0x60641234u}, 0x3000); // add r3,r4,r5; ori r4,r3,0x1234
    assert(arithmetic.size() == 12u * 4u);
    assert(word_at(arithmetic, 0) == 0xb9401269u); // ldr w9, [x19, #16] (r4)
    assert(word_at(arithmetic, 1) == 0xb940166au); // ldr w10, [x19, #20] (r5)
    assert(word_at(arithmetic, 2) == 0x0b0a012bu); // add w11, w9, w10
    assert(word_at(arithmetic, 3) == 0xb9000e6bu); // str w11, [x19, #12] (r3)

    const auto arithmetic_oe = compiler.compile_block({
        (31u << 26) | (3u << 21) | (4u << 16) | (5u << 11) | (40u << 1) | (1u << 10), // subfo
        (31u << 26) | (3u << 21) | (4u << 16) | (104u << 1) | (1u << 10) // nego
    }, 0x3480);
    assert(arithmetic_oe.size() > 2u * 4u);
    const auto arithmetic_x = compiler.compile_block({
        0x7c642850u, // subf r3,r4,r5
        0x7c6429d6u, // mullw r3,r4,r5
        0x7c6400d0u  // neg r3,r4
    }, 0x3400);
    assert(arithmetic_x.size() == 14u * 4u);
    assert(word_at(arithmetic_x, 0) == 0xb9401269u);
    assert(word_at(arithmetic_x, 1) == 0xb940166au);
    assert(word_at(arithmetic_x, 2) == 0x4b09014bu); // sub w11, w10, w9
    assert(word_at(arithmetic_x, 3) == 0xb9000e6bu);
    assert(word_at(arithmetic_x, 6) == 0x1b0a7d2bu); // mul w11, w9, w10
    assert(word_at(arithmetic_x, 8) == 0xb9401269u); // ldr w9, [x19, #16] (r4)
    assert(word_at(arithmetic_x, 9) == 0x4b0903ebu); // sub w11, wzr, w9
    assert(word_at(arithmetic_x, 10) == 0xb9000e6bu);

    // subf. and mullw. must update CR0 from their 32-bit results.
    const auto record_arithmetic = compiler.compile_block({
        (31u << 26) | (3u << 21) | (4u << 16) | (5u << 11) |
            (40u << 1) | 1u, // subf.
        (31u << 26) | (6u << 21) | (7u << 16) | (8u << 11) |
            (235u << 1) | 1u // mullw.
    }, 0x3f80);
    const auto cr_store = 0xb9000000u |
        ((offsetof(nr360::CpuState, cr) / 4u) << 10) | (20u << 5) | 12u;
    unsigned record_cr_stores = 0;
    for (std::size_t n = 0; n < record_arithmetic.size() / 4u; ++n)
        if (word_at(record_arithmetic, n) == cr_store) ++record_cr_stores;
    assert(record_cr_stores == 2u);

    // neg., extsh., extsb. and cntlzw. all record their result in CR0.
    const auto record_unary = compiler.compile_block({
        (31u << 26) | (3u << 21) | (4u << 16) | (104u << 1) | 1u, // neg.
        (31u << 26) | (5u << 21) | (6u << 16) | (922u << 1) | 1u, // extsh.
        (31u << 26) | (7u << 21) | (8u << 16) | (954u << 1) | 1u, // extsb.
        (31u << 26) | (9u << 21) | (10u << 16) | (26u << 1) | 1u // cntlzw.
    }, 0x3f90);
    unsigned unary_cr_stores = 0;
    for (std::size_t n = 0; n < record_unary.size() / 4u; ++n)
        if (word_at(record_unary, n) == cr_store) ++unary_cr_stores;
    assert(unary_cr_stores == 4u);

    const auto xer_load = 0xb9400000u |
        ((offsetof(nr360::CpuState, xer) / 4u) << 10) | (20u << 5) | 13u;
    const auto xer_store = 0xb9000000u |
        ((offsetof(nr360::CpuState, xer) / 4u) << 10) | (20u << 5) | 13u;

    const auto mullwo = compiler.compile_block({
        (31u << 26) | (3u << 21) | (4u << 16) | (5u << 11) |
            (235u << 1) | (1u << 10) // mullwo r3,r4,r5
    }, 0x3fc8);
    bool mullwo_xer_load = false;
    bool mullwo_xer_store = false;
    for (std::size_t n = 0; n < mullwo.size() / 4u; ++n) {
        mullwo_xer_load |= word_at(mullwo, n) == xer_load;
        mullwo_xer_store |= word_at(mullwo, n) == xer_store;
    }
    assert(mullwo_xer_load && mullwo_xer_store);
    assert(mullwo.size() > 8u * 4u);

    const auto unary = compiler.compile_block(
        {0x7c8328f8u, 0x7c830734u, 0x7c830774u, 0x7c830034u}, 0x3800);
    assert(unary.size() == 17u * 4u);
    assert(word_at(unary, 2) == 0x2a0a012bu); // orr w11, w9, w10
    assert(word_at(unary, 3) == 0x2a2b03ebu); // mvn w11, w11
    assert(word_at(unary, 6) == 0x13003d2bu); // sxth w11, w9
    assert(word_at(unary, 9) == 0x13001d2bu); // sxtb w11, w9
    assert(word_at(unary, 12) == 0x5ac0112bu); // clz w11, w9

    // Exercise every currently lowered D-form arithmetic/logical immediate
    // family, including signed immediates and the RA=0 addis special case.
    const auto immediate_families = compiler.compile_block({
        (15u << 26) | (3u << 21) | 0xffffu, // addis r3,r0,-1
        (7u << 26) | (5u << 21) | (6u << 16) | 0xfffdu, // mulli r5,r6,-3
        (25u << 26) | (8u << 21) | (7u << 16) | 0x1234u, // oris r7,r8,0x1234
        (26u << 26) | (10u << 21) | (9u << 16) | 0x5678u, // xori r9,r10,0x5678
        (27u << 26) | (12u << 21) | (11u << 16) | 0x9abcu // xoris r11,r12,0x9abc
    }, 0x3c00);
    assert(immediate_families.size() == 28u * 4u);
    assert(word_at(immediate_families, 0) == 0x52800009u); // addis RA=0 uses zero
    assert(word_at(immediate_families, 3) == 0x0b0a012bu); // addis addition
    assert(word_at(immediate_families, 4) == 0xb9000e6bu); // addis destination r3
    assert(word_at(immediate_families, 5) == 0xb9401a69u); // mulli source r6
    assert(word_at(immediate_families, 8) == 0x1b0a7d2bu); // mulli
    assert(word_at(immediate_families, 9) == 0xb900166bu); // mulli destination r5
    assert(word_at(immediate_families, 10) == 0xb9402269u); // oris source r8
    assert(word_at(immediate_families, 13) == 0x2a0a012bu); // oris
    assert(word_at(immediate_families, 14) == 0xb9001e6bu); // oris destination r7
    assert(word_at(immediate_families, 15) == 0xb9402a69u); // xori source r10
    assert(word_at(immediate_families, 18) == 0x4a0a012bu); // xori
    assert(word_at(immediate_families, 19) == 0xb900266bu); // xori destination r9
    assert(word_at(immediate_families, 20) == 0xb9403269u); // xoris source r12
    assert(word_at(immediate_families, 23) == 0x4a0a012bu); // xoris
    assert(word_at(immediate_families, 24) == 0xb9002e6bu); // xoris destination r11

    // Rotate/mask instructions preserve PPC bit numbering and wrapping masks.
    const auto rotate = compiler.compile_block({
        (21u << 26) | (3u << 21) | (4u << 16) | (5u << 11) |
            (0u << 6) | (31u << 1), // rlwinm r4,r3,5,0,31
        (20u << 26) | (6u << 21) | (7u << 16) | (2u << 11) |
            (28u << 6) | (3u << 1) // rlwimi r7,r6,2,28,3 (wrapping mask)
    }, 0x3e00);
    assert(rotate.size() == 20u * 4u);
    assert(word_at(rotate, 1) == 0x13896d2au); // extr w10,w9,w9,#27 (ROR 5)
    assert(word_at(rotate, 4) == 0x0a0c014bu); // and w11,w10,w12
    assert(word_at(rotate, 7) == 0x1389792au); // extr w10,w9,w9,#30 (ROR 2)

    const auto rotate_register = compiler.compile_block({
        (23u << 26) | (3u << 21) | (4u << 16) | (5u << 11) |
            (28u << 6) | (3u << 1) // rlwnm r4,r3,r5,28,3
    }, 0x3e80);
    assert(rotate_register.size() == 11u * 4u);
    assert(word_at(rotate_register, 2) == 0x4b0a03ecu); // sub w12,wzr,w10
    assert(word_at(rotate_register, 3) == 0x1acc2d2au); // rorv w10,w9,w12

    const auto rotate_record_forms = compiler.compile_block({
        (21u << 26) | (3u << 21) | (4u << 16) | (5u << 11) |
            (0u << 6) | (31u << 1) | 1u, // rlwinm.
        (20u << 26) | (6u << 21) | (7u << 16) | (2u << 11) |
            (28u << 6) | (3u << 1) | 1u, // rlwimi.
        (23u << 26) | (8u << 21) | (9u << 16) | (10u << 11) |
            (28u << 6) | (3u << 1) | 1u  // rlwnm.
    }, 0x3ec0);
    bool rotate_record_cr_store = false;
    for (std::size_t n = 0; n < rotate_record_forms.size() / 4u; ++n)
        rotate_record_cr_store |= word_at(rotate_record_forms, n) == (0xb9000000u | ((offsetof(nr360::CpuState, cr) / 4u) << 10) | (20u << 5) | 12u);
    assert(rotate_record_cr_store);

    const auto extra_logic = compiler.compile_block({
        (31u << 26) | (3u << 21) | (4u << 16) | (5u << 11) | (284u << 1), // eqv r4,r3,r5
        (31u << 26) | (6u << 21) | (7u << 16) | (8u << 11) | (476u << 1) // nand r7,r6,r8
    }, 0x3f80);
    assert(extra_logic.size() == 13u * 4u);
    assert(word_at(extra_logic, 2) == 0x4a0a012bu); // eor w11,w9,w10
    assert(word_at(extra_logic, 3) == 0x2a2b03ebu); // mvn w11,w11
    assert(word_at(extra_logic, 7) == 0x0a0a012bu); // and w11,w9,w10
    assert(word_at(extra_logic, 8) == 0x2a2b03ebu); // mvn w11,w11

    const auto logic_record = compiler.compile_block({
        (31u << 26) | (3u << 21) | (4u << 16) | (5u << 11) | (284u << 1) | 1u // eqv. r4,r3,r5
    }, 0x3fc0);
    bool logic_record_cr_store = false;
    for (std::size_t n = 0; n < logic_record.size() / 4u; ++n)
        logic_record_cr_store |= word_at(logic_record, n) ==
            (0xb9000000u | ((offsetof(nr360::CpuState, cr) / 4u) << 10) | (20u << 5) | 12u);
    assert(logic_record_cr_store);

    const auto complement_logic = compiler.compile_block({
        (31u << 26) | (3u << 21) | (4u << 16) | (5u << 11) | (60u << 1), // andc r4,r3,r5
        (31u << 26) | (6u << 21) | (7u << 16) | (8u << 11) | (412u << 1) // orc r7,r6,r8
    }, 0x3f80);
    assert(complement_logic.size() == 13u * 4u);
    assert(word_at(complement_logic, 2) == 0x2a2a03eau); // mvn w10,w10
    assert(word_at(complement_logic, 3) == 0x0a0a012bu); // and w11,w9,w10
    assert(word_at(complement_logic, 7) == 0x2a2a03eau); // mvn w10,w10
    assert(word_at(complement_logic, 8) == 0x2a0a012bu); // orr w11,w9,w10

    // Rc forms update CR0 from the logical result and preserve XER[SO].
    const auto logical_record_families = compiler.compile_block({
        (31u << 26) | (3u << 21) | (4u << 16) | (5u << 11) | (444u << 1) | 1u, // or.
        (31u << 26) | (6u << 21) | (7u << 16) | (8u << 11) | (316u << 1) | 1u, // xor.
        (31u << 26) | (9u << 21) | (10u << 16) | (11u << 11) | (28u << 1) | 1u, // and.
        (31u << 26) | (12u << 21) | (13u << 16) | (14u << 11) | (476u << 1) | 1u, // nand.
        (31u << 26) | (15u << 21) | (16u << 16) | (17u << 11) | (60u << 1) | 1u, // andc.
        (31u << 26) | (18u << 21) | (19u << 16) | (20u << 11) | (412u << 1) | 1u, // orc.
        (31u << 26) | (21u << 21) | (22u << 16) | (23u << 11) | (124u << 1) | 1u  // nor.
    }, 0x3f84);
    bool saw_record_cr_store = false;
    bool saw_signed_lt_condition = false;
    bool saw_signed_gt_condition = false;
    for (std::size_t n = 0; n < logical_record_families.size() / 4u; ++n) {
        const auto word = word_at(logical_record_families, n);
        saw_record_cr_store |= word ==
            (0xb9000000u | ((offsetof(nr360::CpuState, cr) / 4u) << 10) | (20u << 5) | 12u);
        saw_signed_lt_condition |= word == 0x1a9fa7e9u; // cset w9, LT
        saw_signed_gt_condition |= word == 0x1a9fd7eau; // cset w10, GT
    }
    assert(saw_record_cr_store);
    assert(saw_signed_lt_condition && saw_signed_gt_condition);

    const auto shifts = compiler.compile_block({
        (31u << 26) | (3u << 21) | (4u << 16) | (5u << 11) | (24u << 1), // slw r4,r3,r5
        (31u << 26) | (6u << 21) | (7u << 16) | (8u << 11) | (536u << 1) // srw r7,r6,r8
    }, 0x3f90);
    assert(shifts.size() == 21u * 4u);
    assert(word_at(shifts, 2) == 0x1aca212bu); // lslv w11,w9,w10
    assert(word_at(shifts, 7) == 0x1a9f016bu); // csel w11,w11,wzr,eq
    assert(word_at(shifts, 11) == 0x1aca252bu); // lsrv w11,w9,w10
    assert(word_at(shifts, 16) == 0x1a9f016bu);

    const auto shift_record_forms = compiler.compile_block({
        (31u << 26) | (3u << 21) | (4u << 16) | (5u << 11) | (24u << 1) | 1u, // slw.
        (31u << 26) | (6u << 21) | (7u << 16) | (8u << 11) | (536u << 1) | 1u // srw.
    }, 0x3fc0);
    bool shift_record_cr_store = false;
    for (std::size_t n = 0; n < shift_record_forms.size() / 4u; ++n)
        shift_record_cr_store |= word_at(shift_record_forms, n) == (0xb9000000u | ((offsetof(nr360::CpuState, cr) / 4u) << 10) | (20u << 5) | 12u);
    assert(shift_record_cr_store);

    // Compare instructions update the selected CR field; andi. updates CR0.
    const auto cr_updates = compiler.compile_block({
        (11u << 26) | (3u << 23) | (4u << 16) | 0xfffeu, // cmpwi cr3,r4,-2
        (10u << 26) | (2u << 23) | (5u << 16) | 0x8001u, // cmplwi cr2,r5,0x8001
        (31u << 26) | (1u << 23) | (6u << 16) | (7u << 11) | (0u << 1), // cmpw cr1,r6,r7
        (31u << 26) | (4u << 23) | (8u << 16) | (9u << 11) | (32u << 1), // cmplw cr4,r8,r9
        (28u << 26) | (10u << 21) | (11u << 16) | 0x00ffu // andi. r11,r10,0xff
    }, 0x3fA0);
    assert(cr_updates.size() % 4u == 0);
    const auto cr_store_encoding = 0xb9000000u |
        ((offsetof(nr360::CpuState, cr) / 4u) << 10) | (20u << 5) | 12u;
    bool cr_updates_store = false;
    for (std::size_t n = 0; n < cr_updates.size() / 4u; ++n)
        cr_updates_store |= word_at(cr_updates, n) == cr_store_encoding;
    assert(cr_updates_store);
    assert(word_at(cr_updates, 0) == 0xb9401269u); // cmpwi loads r4
    assert(word_at(cr_updates, 1) == 0x529fffcau); // sign-extended -2
    assert(word_at(cr_updates, 2) == 0x72bfffeau);
    assert(word_at(cr_updates, 3) == 0x6b0a013fu); // cmp w9,w10

    const auto fallthrough_pc = compiler.compile_block({0x38600001u}, 0x5000);
    assert(word_at(fallthrough_pc, fallthrough_pc.size() / 4u - 3u) == 0x528a0089u);
    assert(word_at(fallthrough_pc, fallthrough_pc.size() / 4u - 2u) == 0x72a00009u);
    assert(word_at(fallthrough_pc, fallthrough_pc.size() / 4u - 1u) ==
        (0xb9000000u | ((offsetof(nr360::CpuState, pc) / 4u) << 10) | (20u << 5) | 9u));

    const auto logical_record = compiler.compile_block({
        (28u << 26) | (3u << 21) | (4u << 16) | 0x00ffu // andi. r4,r3,0xff
    }, 0x3fe0);
    assert(logical_record.size() > 5u * 4u);
    assert(word_at(logical_record, 4) == 0xb900126bu); // store result in r4

    // addic/addic. and subfic update XER[CA] in native code.
    const auto xer_carry = compiler.compile_block({
        (12u << 26) | (3u << 21) | (4u << 16) | 0xffffu, // addic r3,r4,-1
        (13u << 26) | (5u << 21) | (6u << 16) | 1u, // addic. r5,r6,1
        (8u << 26) | (7u << 21) | (8u << 16) | 0xfffeu // subfic r7,r8,-2
    }, 0x3fa8);
    bool saw_xer_load = false;
    bool saw_xer_store = false;
    for (std::size_t n = 0; n < xer_carry.size() / 4u; ++n) {
        saw_xer_load |= word_at(xer_carry, n) == xer_load;
        saw_xer_store |= word_at(xer_carry, n) == xer_store;
    }
    assert(saw_xer_load && saw_xer_store);
    assert(xer_carry.size() > 3u * 16u * 4u);

    // addze/addme consume and update XER[CA], with Rc forms updating CR0.
    const auto xer_extended_add = compiler.compile_block({
        (31u << 26) | (3u << 21) | (4u << 16) | (202u << 1), // addze r3,r4
        (31u << 26) | (5u << 21) | (6u << 16) | (234u << 1) | 1u // addme. r5,r6
    }, 0x3fac);
    bool extended_add_xer_load = false;
    bool extended_add_xer_store = false;
    for (std::size_t n = 0; n < xer_extended_add.size() / 4u; ++n) {
        extended_add_xer_load |= word_at(xer_extended_add, n) == xer_load;
        extended_add_xer_store |= word_at(xer_extended_add, n) == xer_store;
    }
    assert(extended_add_xer_load && extended_add_xer_store);
    assert(xer_extended_add.size() > 2u * 20u * 4u);

    // OE variants of addze/addme update OV and sticky SO in native code.
    const auto xer_extended_add_oe = compiler.compile_block({
        (31u << 26) | (3u << 21) | (4u << 16) | (202u << 1) | (1u << 10), // addzeo r3,r4
        (31u << 26) | (5u << 21) | (6u << 16) | (234u << 1) | (1u << 10) | 1u // addmeo. r5,r6
    }, 0x3fb0);
    assert(xer_extended_add_oe.size() > 2u * 25u * 4u);

    // Register carry arithmetic: addc, adde., subfc and subfe update CA.
    const auto xer_register_carry = compiler.compile_block({
        (31u << 26) | (3u << 21) | (4u << 16) | (5u << 11) | (10u << 1), // addc r3,r4,r5
        (31u << 26) | (6u << 21) | (7u << 16) | (8u << 11) | (138u << 1) | 1u, // adde. r6,r7,r8
        (31u << 26) | (9u << 21) | (10u << 16) | (11u << 11) | (8u << 1), // subfc r9,r10,r11
        (31u << 26) | (12u << 21) | (13u << 16) | (14u << 11) | (136u << 1) // subfe r12,r13,r14
    }, 0x3fb8);
    bool register_carry_load = false;
    bool register_carry_store = false;
    for (std::size_t n = 0; n < xer_register_carry.size() / 4u; ++n) {
        register_carry_load |= word_at(xer_register_carry, n) == xer_load;
        register_carry_store |= word_at(xer_register_carry, n) == xer_store;
    }
    assert(register_carry_load && register_carry_store);
    assert(xer_register_carry.size() > 4u * 20u * 4u);

    // OE forms of addc and subfc lower their signed overflow updates.
    const auto xer_register_carry_oe = compiler.compile_block({
        (31u << 26) | (3u << 21) | (4u << 16) | (5u << 11) | (10u << 1) | (1u << 10), // addco
        (31u << 26) | (6u << 21) | (7u << 16) | (8u << 11) | (8u << 1) | (1u << 10) | 1u // subfco.
    }, 0x3fbc);
    assert(xer_register_carry_oe.size() > 2u * 25u * 4u);

    // addeo and subfeo lower both carry and signed-overflow status updates.
    const auto xer_extended_carry_oe = compiler.compile_block({
        (31u << 26) | (3u << 21) | (4u << 16) | (5u << 11) |
            (138u << 1) | (1u << 10), // addeo r3,r4,r5
        (31u << 26) | (6u << 21) | (7u << 16) | (8u << 11) |
            (136u << 1) | (1u << 10) // subfeo r6,r7,r8
    }, 0x3fc4);
    bool extended_oe_xer_load = false;
    bool extended_oe_xer_store = false;
    for (std::size_t n = 0; n < xer_extended_carry_oe.size() / 4u; ++n) {
        extended_oe_xer_load |= word_at(xer_extended_carry_oe, n) == xer_load;
        extended_oe_xer_store |= word_at(xer_extended_carry_oe, n) == xer_store;
    }
    assert(extended_oe_xer_load && extended_oe_xer_store);
    assert(xer_extended_carry_oe.size() > 2u * 30u * 4u);

    // addo updates XER[OV] and sticky XER[SO] in the native translation.
    const auto add_overflow_native = compiler.compile_block({
        (31u << 26) | (3u << 21) | (4u << 16) | (5u << 11) | (778u << 1) | 1u
    }, 0x3fb4);
    assert(add_overflow_native.size() > 10u * 4u);

    // mfcr reads the whole CR and mtcrf replaces only selected CR fields.
    const auto cr_transfers = compiler.compile_block({
        (31u << 26) | (3u << 21) | (19u << 1), // mfcr r3
        (31u << 26) | (4u << 21) | (0x80u << 12) | (144u << 1) // mtcrf 0x80,r4
    }, 0x3fB0);
    assert(cr_transfers.size() == 18u * 4u);
    assert(word_at(cr_transfers, 0) ==
           (0xb9400000u | ((offsetof(nr360::CpuState, cr) / 4u) << 10) | (20u << 5) | 9u));
    assert(word_at(cr_transfers, 1) == 0xb9000e69u);
    assert(word_at(cr_transfers, 14) ==
           (0xb9000000u | ((offsetof(nr360::CpuState, cr) / 4u) << 10) | (20u << 5) | 10u));

    // LR/CTR moves access the special-register fields through x20, the
    // CpuState pointer supplied by the dynamic-recompiler calling convention.
    const auto special_registers = compiler.compile_block({
        (31u << 26) | (3u << 21) | (8u << 16) | (339u << 1), // mflr r3
        (31u << 26) | (4u << 21) | (8u << 16) | (467u << 1), // mtlr r4
        (31u << 26) | (5u << 21) | (9u << 16) | (339u << 1), // mfctr r5
        (31u << 26) | (6u << 21) | (9u << 16) | (467u << 1)  // mtctr r6
    }, 0x3fa0);
    assert(special_registers.size() == 11u * 4u);
    assert(word_at(special_registers, 0) ==
           (0xb9400000u | ((offsetof(nr360::CpuState, lr) / 4u) << 10) | (20u << 5) | 9u));
    assert(word_at(special_registers, 1) == 0xb9000e69u); // str w9, [x19, #12]
    assert(word_at(special_registers, 2) == 0xb9401269u); // ldr w9, [x19, #16]
    assert(word_at(special_registers, 3) ==
           (0xb9000000u | ((offsetof(nr360::CpuState, lr) / 4u) << 10) | (20u << 5) | 9u));
    assert(word_at(special_registers, 4) ==
           (0xb9400000u | ((offsetof(nr360::CpuState, ctr) / 4u) << 10) | (20u << 5) | 9u));
    assert(word_at(special_registers, 5) == 0xb9001669u); // str w9, [x19, #20]
    assert(word_at(special_registers, 6) == 0xb9401a69u); // ldr w9, [x19, #24]
    assert(word_at(special_registers, 7) ==
           (0xb9000000u | ((offsetof(nr360::CpuState, ctr) / 4u) << 10) | (20u << 5) | 9u));

    // A linked branch records the guest return address in CpuState::lr.
    const auto linked_branch = compiler.compile_block({0x48000001u}, 0x4100);
    assert(linked_branch.size() == 7u * 4u);
    assert(word_at(linked_branch, 0) == 0x52882089u); // movz w9, #0x4104
    assert(word_at(linked_branch, 1) == 0x72a00009u); // movk w9, #0, lsl #16
    assert(word_at(linked_branch, 2) ==
           (0xb9000000u | ((offsetof(nr360::CpuState, lr) / 4u) << 10) | (20u << 5) | 9u));
    assert(word_at(linked_branch, 3) == 0x17fffffdu); // b to the block's own address

    // Direct conditional branches lower CR/CTR predicates to AArch64
    // conditional exits and preserve the guest CTR/LR state.
    const auto bc_unconditional = compiler.compile_block({
        (16u << 26) | (20u << 21) | 4u, // bc BO=20: ignore CR and CTR
        0x38600001u
    }, 0x4200);
    assert(word_at(bc_unconditional, 0) == 0x14000001u);

    const auto bc_cr = compiler.compile_block({
        (16u << 26) | (12u << 21) | (2u << 16) | 4u, // bc if CR bit 2 is set
        0x38600001u
    }, 0x4240);
    assert((word_at(bc_cr, 7) & 0xff000010u) == 0x54000000u);
    assert((word_at(bc_cr, 8) & 0xfc000000u) == 0x14000000u);

    const auto bc_ctr = compiler.compile_block({
        (16u << 26) | (16u << 21) | 4u, // bdnz: decrement CTR and branch if nonzero
        0x38600001u
    }, 0x4280);
    assert(word_at(bc_ctr, 0) ==
           (0xb9400000u | ((offsetof(nr360::CpuState, ctr) / 4u) << 10) | (20u << 5) | 9u));
    assert((word_at(bc_ctr, 6) & 0xff000010u) == 0x54000000u);
    assert((word_at(bc_ctr, 7) & 0xfc000000u) == 0x14000000u);

    // PPC effective addresses are 32-bit and wrap at 0xffffffff.
    // The branch at 0xfffffffc targets the second instruction at address 0.
    const auto wrapped_branch = compiler.compile_block(
        {0x48000004u, 0x38600001u}, 0xfffffffcu);
    assert(wrapped_branch.size() == 9u * 4u);
    assert(word_at(wrapped_branch, 0) == 0x14000001u); // b +4 to wrapped block entry

    // bclr/bcctr write the aligned guest destination to CpuState::pc and
    // branch to the end of the translated block for dispatcher resolution.
    const auto indirect_branch = compiler.compile_block({
        (31u << 26) | (20u << 21) | (16u << 1) | 1u, // bclrl
        (31u << 26) | (20u << 21) | (528u << 1) | 1u // bcctrl
    }, 0x4300);
    const auto pc_store = 0xb9000000u |
        ((offsetof(nr360::CpuState, pc) / 4u) << 10) | (20u << 5) | 9u;
    bool saw_indirect_pc_store = false;
    for (std::size_t n = 0; n < indirect_branch.size() / 4u; ++n)
        saw_indirect_pc_store |= word_at(indirect_branch, n) == pc_store;
    assert(saw_indirect_pc_store);
    assert(indirect_branch.size() > 2u * 8u * 4u);

    bool rejected_indirect_bcctr = false;
    try {
        (void)compiler.compile_block({
            (31u << 26) | (16u << 21) | (528u << 1) // bcctr with BO[2]=0
        }, 0x4340);
    } catch (const std::runtime_error&) {
        rejected_indirect_bcctr = true;
    }
    assert(rejected_indirect_bcctr);

    // Load/store instructions call the bounded GuestMemory helper. D-form
    // and indexed effective addresses share the same checked helper path.
    const auto memory_ops = compiler.compile_block({
        (34u << 26) | (3u << 21) | (4u << 16) | 0xfff0u, // lbz r3,-16(r4)
        (40u << 26) | (5u << 21) | (6u << 16) | 2u, // lhz r5,2(r6)
        (42u << 26) | (7u << 21) | (8u << 16) | 4u, // lha r7,4(r8)
        (32u << 26) | (9u << 21) | (10u << 16) | 8u, // lwz r9,8(r10)
        (38u << 26) | (11u << 21) | (12u << 16) | 1u, // stb r11,1(r12)
        (44u << 26) | (13u << 21) | (14u << 16) | 2u, // sth r13,2(r14)
        (36u << 26) | (15u << 21) | (16u << 16) | 4u, // stw r15,4(r16)
        (31u << 26) | (17u << 21) | (18u << 16) | (19u << 11) | (87u << 1), // lbzx
        (31u << 26) | (20u << 21) | (21u << 16) | (22u << 11) | (279u << 1), // lhzx
        (31u << 26) | (23u << 21) | (24u << 16) | (25u << 11) | (343u << 1), // lhax
        (31u << 26) | (26u << 21) | (27u << 16) | (28u << 11) | (23u << 1), // lwzx
        (31u << 26) | (29u << 21) | (30u << 16) | (31u << 11) | (215u << 1), // stbx
        (31u << 26) | (3u << 21) | (4u << 16) | (5u << 11) | (407u << 1), // sthx
        (31u << 26) | (6u << 21) | (7u << 16) | (8u << 11) | (151u << 1) // stwx
    }, 0x4380);
    bool memory_helper_call = false;
    bool memory_fault_branch = false;
    bool memory_pc_store = false;
    for (std::size_t n = 0; n < memory_ops.size() / 4u; ++n) {
        const auto word = word_at(memory_ops, n);
        memory_helper_call |= word == 0xd63f0200u; // blr x16
        memory_fault_branch |= (word & 0xff000010u) == 0x54000000u;
        memory_pc_store |= word == (0xb9000000u | ((offsetof(nr360::CpuState, pc) / 4u) << 10) | (20u << 5) | 12u);
    }
    assert(memory_helper_call && memory_fault_branch && memory_pc_store);

    bool unsupported = false;
    try {
        (void)compiler.compile_block({0xffffffffu}, 0x4000);
    } catch (const std::runtime_error&) {
        unsupported = true;
    }
    assert(unsupported);

    bool external_branch = false;
    try {
        (void)compiler.compile_block({0x48000020u}, 0x5000);
    } catch (const std::runtime_error&) {
        external_branch = true;
    }
    assert(external_branch);

    const auto dispatcher_branch = compiler.compile_block({0x48000020u}, 0x5000, true);
    assert(dispatcher_branch.size() > 7u * 4u); // external target is emitted as an exit stub
    const auto dispatcher_self_loop = compiler.compile_block({0x48000000u}, 0x5100, true);
    assert(dispatcher_self_loop.size() > 7u * 4u);

    bool unaligned_start = false;
    try {
        (void)compiler.compile_block({0x38600001u}, 0x1001);
    } catch (const std::invalid_argument&) {
        unaligned_start = true;
    }
    assert(unaligned_start);
}
