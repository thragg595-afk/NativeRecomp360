#include "nr360/arm64_encoder.hpp"

#include <cassert>
#include <cstdint>
#include <stdexcept>

int main() {
    nr360::Arm64Encoder encoder;
    encoder.add_w(0, 1, 2);          // add w0, w1, w2
    encoder.sub_w(3, 4, 5);          // sub w3, w4, w5
    encoder.mul_w(6, 7, 8);          // mul w6, w7, w8
    encoder.movz_w(0, 0x1234);       // movz w0, #0x1234
    encoder.movk_w(1, 0xabcd, 16);   // movk w1, #0xabcd, lsl #16
    encoder.cmp_w(2, 3);             // cmp w2, w3
    encoder.ldr_w(9, 10, 12);        // ldr w9, [x10, #12]
    encoder.str_w(11, 12, 16);       // str w11, [x12, #16]
    encoder.b(16);                   // b +16
    encoder.b_cond(8, 0);             // b.eq +8
    encoder.ret();

    const auto& words = encoder.words();
    assert(words.size() == 11);
    assert(words[0] == 0x0b020020u);
    assert(words[1] == 0x4b050083u);
    assert(words[2] == 0x1b087ce6u);
    assert(words[3] == 0x52824680u);
    assert(words[4] == 0x72b579a1u);
    assert(words[5] == 0x6b03005fu);
    assert(words[6] == 0xb9400d49u);
    assert(words[7] == 0xb900118bu);
    assert(words[8] == 0x14000004u);
    assert(words[9] == 0x54000040u);
    assert(words[10] == 0xd65f03c0u);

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
}
