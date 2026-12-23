#pragma once

#include <cstddef>
#include <cstdint>
#include <vector>

namespace nr360 {

// Small AArch64 instruction encoder. Words are returned in host-independent
// little-endian byte order, suitable for an AArch64 code buffer.
class Arm64Encoder {
public:
    void add_w(unsigned rd, unsigned rn, unsigned rm);
    void sub_w(unsigned rd, unsigned rn, unsigned rm);
    void mul_w(unsigned rd, unsigned rn, unsigned rm);
    void smull_x(unsigned rd, unsigned rn, unsigned rm);
    void sxtw_x(unsigned rd, unsigned rn);
    void cmp_x(unsigned rn, unsigned rm);
    void orr_w(unsigned rd, unsigned rn, unsigned rm);
    void eor_w(unsigned rd, unsigned rn, unsigned rm);
    void and_w(unsigned rd, unsigned rn, unsigned rm);
    void mvn_w(unsigned rd, unsigned rm);
    void sxth_w(unsigned rd, unsigned rn);
    void sxtb_w(unsigned rd, unsigned rn);
    void clz_w(unsigned rd, unsigned rn);
    void extr_w(unsigned rd, unsigned rn, unsigned rm, unsigned lsb);
    void rorv_w(unsigned rd, unsigned rn, unsigned rm);
    void lslv_w(unsigned rd, unsigned rn, unsigned rm);
    void lsrv_w(unsigned rd, unsigned rn, unsigned rm);
    void csel_w(unsigned rd, unsigned rn, unsigned rm, unsigned condition);
    void cset_w(unsigned rd, unsigned condition);
    void movz_w(unsigned rd, std::uint16_t immediate, unsigned shift = 0);
    void movz_x(unsigned rd, std::uint16_t immediate, unsigned shift = 0);
    void mov_x(unsigned rd, unsigned rn);
    void movk_w(unsigned rd, std::uint16_t immediate, unsigned shift = 0);
    void movk_x(unsigned rd, std::uint16_t immediate, unsigned shift = 0);
    void cmp_w(unsigned rn, unsigned rm);
    void ldr_w(unsigned rt, unsigned rn, unsigned byte_offset);
    void str_w(unsigned rt, unsigned rn, unsigned byte_offset);
    void b(std::int32_t byte_offset);
    void b_cond(std::int32_t byte_offset, unsigned condition);
    // Patch an already-emitted branch. byte_offset is relative to the branch
    // instruction address, as required by the AArch64 B/B.cond encodings.
    void patch_b(std::size_t instruction_index, std::int32_t byte_offset);
    void patch_b_cond(std::size_t instruction_index, std::int32_t byte_offset);
    void blr_x(unsigned rn);
    void ret();

    const std::vector<std::uint8_t>& bytes() const noexcept { return bytes_; }
    const std::vector<std::uint32_t>& words() const noexcept { return words_; }

private:
    void emit(std::uint32_t instruction);
    void replace(std::size_t instruction_index, std::uint32_t instruction);
    static void check_register(unsigned reg);
    static void check_branch_offset(std::int32_t byte_offset, unsigned bits);
    std::vector<std::uint32_t> words_;
    std::vector<std::uint8_t> bytes_;
};

} // namespace nr360
