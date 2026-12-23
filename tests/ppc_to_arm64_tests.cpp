#include "nr360/ppc_to_arm64.hpp"

#include <cassert>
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
    assert(addi.size() == 5u * 4u);
    assert(word_at(addi, 0) == 0x52800009u); // movz w9, #0
    assert(word_at(addi, 3) == 0x0b0a012bu); // add w11, w9, w10
    assert(word_at(addi, 4) == 0xb9000e6bu); // str w11, [x19, #12]

    // A PowerPC branch back to the first guest instruction is relocated to
    // the corresponding native instruction index, not guest byte offset.
    const auto loop = compiler.compile_block(
        {0x38600001u, 0x4bfffffcu}, 0x2000);
    assert(loop.size() == 6u * 4u);
    assert(word_at(loop, 5) == 0x17fffffbu); // b -20 bytes

    // Register arithmetic and immediate logical instructions use the same
    // guest GPR storage convention.
    const auto arithmetic = compiler.compile_block(
        {0x7c642a14u, 0x60641234u}, 0x3000); // add r3,r4,r5; ori r4,r3,0x1234
    assert(arithmetic.size() == 9u * 4u);
    assert(word_at(arithmetic, 0) == 0xb9401269u); // ldr w9, [x19, #16] (r4)
    assert(word_at(arithmetic, 1) == 0xb940166au); // ldr w10, [x19, #20] (r5)
    assert(word_at(arithmetic, 2) == 0x0b0a012bu); // add w11, w9, w10
    assert(word_at(arithmetic, 3) == 0xb9000e6bu); // str w11, [x19, #12] (r3)

    const auto arithmetic_x = compiler.compile_block({
        0x7c642850u, // subf r3,r4,r5
        0x7c6429d6u, // mullw r3,r4,r5
        0x7c6400d0u  // neg r3,r4
    }, 0x3400);
    assert(arithmetic_x.size() == 11u * 4u);
    assert(word_at(arithmetic_x, 0) == 0xb9401269u);
    assert(word_at(arithmetic_x, 1) == 0xb940166au);
    assert(word_at(arithmetic_x, 2) == 0x4b09014bu); // sub w11, w10, w9
    assert(word_at(arithmetic_x, 3) == 0xb9000e6bu);
    assert(word_at(arithmetic_x, 6) == 0x1b0a7d2bu); // mul w11, w9, w10
    assert(word_at(arithmetic_x, 8) == 0xb9401269u); // ldr w9, [x19, #16] (r4)
    assert(word_at(arithmetic_x, 9) == 0x4b0903ebu); // sub w11, wzr, w9
    assert(word_at(arithmetic_x, 10) == 0xb9000e6bu);

    const auto unary = compiler.compile_block(
        {0x7c8328f8u, 0x7c830734u, 0x7c830774u, 0x7c830034u}, 0x3800);
    assert(unary.size() == 14u * 4u);
    assert(word_at(unary, 2) == 0x2a0a012bu); // orr w11, w9, w10
    assert(word_at(unary, 3) == 0x2a2b03ebu); // mvn w11, w11
    assert(word_at(unary, 6) == 0x13003d2bu); // sxth w11, w9
    assert(word_at(unary, 9) == 0x13001d2bu); // sxtb w11, w9
    assert(word_at(unary, 12) == 0x5ac0112bu); // clz w11, w9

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

    bool unaligned_start = false;
    try {
        (void)compiler.compile_block({0x38600001u}, 0x1001);
    } catch (const std::invalid_argument&) {
        unaligned_start = true;
    }
    assert(unaligned_start);
}
