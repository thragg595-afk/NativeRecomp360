#include "nr360/arm64_encoder.hpp"

#include <cassert>
#include <cstdint>
#include <stdexcept>

int main() {
    nr360::Arm64Encoder encoder;
    encoder.add_w(0, 1, 2);          // add w0, w1, w2
    encoder.sub_w(3, 4, 5);          // sub w3, w4, w5
    encoder.mul_w(6, 7, 8);          // mul w6, w7, w8
    encoder.smull_x(9, 10, 11);       // smull x9, w10, w11
    encoder.sxtw_x(12, 9);            // sxtw x12, w9
    encoder.cmp_x(9, 12);              // cmp x9, x12
    encoder.lslv_w(1, 2, 3);
    encoder.lsrv_w(4, 5, 6);
    encoder.csel_w(7, 8, 31, 0);
    encoder.movz_w(0, 0x1234);       // movz w0, #0x1234
    encoder.movk_w(1, 0xabcd, 16);   // movk w1, #0xabcd, lsl #16
    encoder.cmp_w(2, 3);             // cmp w2, w3
    encoder.mvn_w(3, 4);
    encoder.sxth_w(5, 6);
    encoder.sxtb_w(7, 8);
    encoder.clz_w(9, 10);
    encoder.ldr_w(9, 10, 12);        // ldr w9, [x10, #12]
    encoder.str_w(11, 12, 16);       // str w11, [x12, #16]
    encoder.b(16);                   // b +16
    encoder.b_cond(8, 0);             // b.eq +8
    encoder.ret();
    encoder.cset_w(10, 11); // cset w10, lt
    encoder.movz_x(16, 0x1234);
    encoder.movk_x(16, 0xabcd, 48);
    encoder.blr_x(16);

    const auto& words = encoder.words();
    assert(words.size() == 25);
    assert(words[0] == 0x0b020020u);
    assert(words[1] == 0x4b050083u);
    assert(words[2] == 0x1b087ce6u);
    assert(words[3] == 0x9b2b7d49u); // smull x9, w10, w11
    assert(words[4] == 0x93407d2cu); // sxtw x12, w9
    assert(words[5] == 0xeb0c013fu); // cmp x9, x12
    assert(words[6] == 0x1ac32041u); // lslv w1, w2, w3
    assert(words[7] == 0x1ac624a4u); // lsrv w4, w5, w6
    assert(words[8] == 0x1a9f0107u); // csel w7, w8, wzr, eq
    assert(words[9] == 0x52824680u);
    assert(words[10] == 0x72b579a1u);
    assert(words[11] == 0x6b03005fu);
    assert(words[12] == 0x2a2403e3u);
    assert(words[13] == 0x13003cc5u);
    assert(words[14] == 0x13001d07u);
    assert(words[15] == 0x5ac01149u);
    assert(words[16] == 0xb9400d49u);
    assert(words[17] == 0xb900118bu);
    assert(words[18] == 0x14000004u);
    assert(words[19] == 0x54000040u);
    assert(words[20] == 0xd65f03c0u);
    assert(words[21] == 0x1a9fa7eau); // cset w10, lt
    assert(words[22] == 0xd2824690u); // movz x16, #0x1234
    assert(words[23] == 0xf2f579b0u); // movk x16, #0xabcd, lsl #48
    assert(words[24] == 0xd63f0200u); // blr x16

    const auto& bytes = encoder.bytes();
    assert(bytes.size() == words.size() * 4);
    assert(bytes[0] == 0x20 && bytes[1] == 0x00 &&
           bytes[2] == 0x02 && bytes[3] == 0x0b);

    bool bad_alignment = false;
    try { nr360::Arm64Encoder invalid; invalid.ldr_w(0, 1, 2); }
    catch (const std::invalid_argument&) { bad_alignment = true; }
    assert(bad_alignment);

    bool bad_range = false;
    try { nr360::Arm64Encoder invalid; invalid.str_w(0, 1, 16384); }
    catch (const std::invalid_argument&) { bad_range = true; }
    assert(bad_range);

    bool bad_register = false;
    try { nr360::Arm64Encoder invalid; invalid.add_w(32, 0, 0); }
    catch (const std::invalid_argument&) { bad_register = true; }
    assert(bad_register);

    bool bad_x_move_shift = false;
    try { nr360::Arm64Encoder invalid; invalid.movz_x(0, 1, 24); }
    catch (const std::invalid_argument&) { bad_x_move_shift = true; }
    assert(bad_x_move_shift);

    bool bad_move_shift = false;
    try { nr360::Arm64Encoder invalid; invalid.movz_w(0, 1, 8); }
    catch (const std::invalid_argument&) { bad_move_shift = true; }
    assert(bad_move_shift);

    bool bad_branch_alignment = false;
    try { nr360::Arm64Encoder invalid; invalid.b(6); }
    catch (const std::invalid_argument&) { bad_branch_alignment = true; }
    assert(bad_branch_alignment);

    bool bad_branch_range = false;
    try { nr360::Arm64Encoder invalid; invalid.b_cond(1 << 20, 0); }
    catch (const std::invalid_argument&) { bad_branch_range = true; }
    assert(bad_branch_range);

    bool bad_condition = false;
    try { nr360::Arm64Encoder invalid; invalid.b_cond(4, 16); }
    catch (const std::invalid_argument&) { bad_condition = true; }
    assert(bad_condition);

    nr360::Arm64Encoder register_moves;
    register_moves.mov_x(0, 21); // mov x0, x21
    assert(register_moves.words().size() == 1);
    assert(register_moves.words()[0] == 0xaa1503e0u);

    // Relocation-style patching: offsets are relative to the branch PC.
    nr360::Arm64Encoder relocations;
    relocations.b(0);
    relocations.b_cond(0, 1); // B.NE
    relocations.patch_b(0, -8);
    relocations.patch_b_cond(1, 12);
    assert(relocations.words()[0] == 0x17fffffeu);
    assert(relocations.words()[1] == 0x54000061u);
    assert(relocations.bytes()[0] == 0xfe);
    assert(relocations.bytes()[1] == 0xff);
    assert(relocations.bytes()[4] == 0x61);
    assert(relocations.bytes()[5] == 0x00);

    bool bad_patch_kind = false;
    try { relocations.patch_b(1, 4); }
    catch (const std::invalid_argument&) { bad_patch_kind = true; }
    assert(bad_patch_kind);

    bool bad_patch_index = false;
    try { relocations.patch_b(2, 4); }
    catch (const std::out_of_range&) { bad_patch_index = true; }
    assert(bad_patch_index);

    bool bad_patch_alignment = false;
    try { relocations.patch_b_cond(1, 6); }
    catch (const std::invalid_argument&) { bad_patch_alignment = true; }
    assert(bad_patch_alignment);

    bool bad_patch_range = false;
    try { relocations.patch_b_cond(1, 1 << 20); }
    catch (const std::invalid_argument&) { bad_patch_range = true; }
    assert(bad_patch_range);
}
