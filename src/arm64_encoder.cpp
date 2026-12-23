#include "nr360/arm64_encoder.hpp"

#include <stdexcept>

namespace nr360 {

void Arm64Encoder::check_register(unsigned reg) {
    if (reg > 31) throw std::invalid_argument("invalid AArch64 register");
}

void Arm64Encoder::check_branch_offset(std::int32_t byte_offset, unsigned bits) {
    if ((byte_offset & 3) != 0)
        throw std::invalid_argument("AArch64 branch offset must be 4-byte aligned");
    const std::int64_t scaled = static_cast<std::int64_t>(byte_offset) / 4;
    const std::int64_t min = -(std::int64_t{1} << (bits - 1));
    const std::int64_t max = (std::int64_t{1} << (bits - 1)) - 1;
    if (scaled < min || scaled > max)
        throw std::invalid_argument("AArch64 branch offset out of range");
}

void Arm64Encoder::emit(std::uint32_t instruction) {
    words_.push_back(instruction);
    bytes_.push_back(static_cast<std::uint8_t>(instruction));
    bytes_.push_back(static_cast<std::uint8_t>(instruction >> 8));
    bytes_.push_back(static_cast<std::uint8_t>(instruction >> 16));
    bytes_.push_back(static_cast<std::uint8_t>(instruction >> 24));
}

void Arm64Encoder::replace(std::size_t instruction_index, std::uint32_t instruction) {
    if (instruction_index >= words_.size())
        throw std::out_of_range("AArch64 instruction index out of range");
    words_[instruction_index] = instruction;
    const std::size_t byte_index = instruction_index * 4;
    bytes_[byte_index] = static_cast<std::uint8_t>(instruction);
    bytes_[byte_index + 1] = static_cast<std::uint8_t>(instruction >> 8);
    bytes_[byte_index + 2] = static_cast<std::uint8_t>(instruction >> 16);
    bytes_[byte_index + 3] = static_cast<std::uint8_t>(instruction >> 24);
}

void Arm64Encoder::add_w(unsigned rd, unsigned rn, unsigned rm) {
    check_register(rd); check_register(rn); check_register(rm);
    emit(0x0b000000u | (rm << 16) | (rn << 5) | rd);
}

void Arm64Encoder::sub_w(unsigned rd, unsigned rn, unsigned rm) {
    check_register(rd); check_register(rn); check_register(rm);
    emit(0x4b000000u | (rm << 16) | (rn << 5) | rd);
}

void Arm64Encoder::mul_w(unsigned rd, unsigned rn, unsigned rm) {
    check_register(rd); check_register(rn); check_register(rm);
    emit(0x1b007c00u | (rm << 16) | (rn << 5) | rd);
}

void Arm64Encoder::smull_x(unsigned rd, unsigned rn, unsigned rm) {
    check_register(rd); check_register(rn); check_register(rm);
    emit(0x9b207c00u | (rm << 16) | (rn << 5) | rd);
}

void Arm64Encoder::sxtw_x(unsigned rd, unsigned rn) {
    check_register(rd); check_register(rn);
    emit(0x93407c00u | (rn << 5) | rd);
}

void Arm64Encoder::cmp_x(unsigned rn, unsigned rm) {
    check_register(rn); check_register(rm);
    emit(0xeb00001fu | (rm << 16) | (rn << 5));
}

void Arm64Encoder::orr_w(unsigned rd, unsigned rn, unsigned rm) {
    check_register(rd); check_register(rn); check_register(rm);
    emit(0x2a000000u | (rm << 16) | (rn << 5) | rd);
}

void Arm64Encoder::eor_w(unsigned rd, unsigned rn, unsigned rm) {
    check_register(rd); check_register(rn); check_register(rm);
    emit(0x4a000000u | (rm << 16) | (rn << 5) | rd);
}

void Arm64Encoder::and_w(unsigned rd, unsigned rn, unsigned rm) {
    check_register(rd); check_register(rn); check_register(rm);
    emit(0x0a000000u | (rm << 16) | (rn << 5) | rd);
}

void Arm64Encoder::mvn_w(unsigned rd, unsigned rm) {
    check_register(rd); check_register(rm);
    emit(0x2a2003e0u | (rm << 16) | rd);
}

void Arm64Encoder::sxth_w(unsigned rd, unsigned rn) {
    check_register(rd); check_register(rn);
    emit(0x13003c00u | (rn << 5) | rd);
}

void Arm64Encoder::sxtb_w(unsigned rd, unsigned rn) {
    check_register(rd); check_register(rn);
    emit(0x13001c00u | (rn << 5) | rd);
}

void Arm64Encoder::clz_w(unsigned rd, unsigned rn) {
    check_register(rd); check_register(rn);
    emit(0x5ac01000u | (rn << 5) | rd);
}

void Arm64Encoder::extr_w(unsigned rd, unsigned rn, unsigned rm, unsigned lsb) {
    check_register(rd); check_register(rn); check_register(rm);
    if (lsb > 31) throw std::invalid_argument("EXTR W shift must be in range 0..31");
    emit(0x13800000u | (rm << 16) | (lsb << 10) | (rn << 5) | rd);
}

void Arm64Encoder::rorv_w(unsigned rd, unsigned rn, unsigned rm) {
    check_register(rd); check_register(rn); check_register(rm);
    emit(0x1ac02c00u | (rm << 16) | (rn << 5) | rd);
}

void Arm64Encoder::lslv_w(unsigned rd, unsigned rn, unsigned rm) {
    check_register(rd); check_register(rn); check_register(rm);
    emit(0x1ac02000u | (rm << 16) | (rn << 5) | rd);
}

void Arm64Encoder::lsrv_w(unsigned rd, unsigned rn, unsigned rm) {
    check_register(rd); check_register(rn); check_register(rm);
    emit(0x1ac02400u | (rm << 16) | (rn << 5) | rd);
}

void Arm64Encoder::csel_w(unsigned rd, unsigned rn, unsigned rm, unsigned condition) {
    check_register(rd); check_register(rn); check_register(rm);
    if (condition > 15) throw std::invalid_argument("invalid AArch64 condition code");
    emit(0x1a800000u | (rm << 16) | (condition << 12) | (rn << 5) | rd);
}

void Arm64Encoder::cset_w(unsigned rd, unsigned condition) {
    check_register(rd);
    if (condition > 15) throw std::invalid_argument("invalid AArch64 condition code");
    // CSET is the CSINC alias with both sources WZR and inverted condition.
    emit(0x1a9f07e0u | ((condition ^ 1u) << 12) | rd);
}

void Arm64Encoder::movz_w(unsigned rd, std::uint16_t immediate, unsigned shift) {
    check_register(rd);
    if (shift != 0 && shift != 16)
        throw std::invalid_argument("MOVZ W shift must be 0 or 16");
    emit(0x52800000u | ((shift / 16u) << 21) |
         (static_cast<std::uint32_t>(immediate) << 5) | rd);
}

void Arm64Encoder::mov_x(unsigned rd, unsigned rn) {
    check_register(rd); check_register(rn);
    emit(0xaa0003e0u | (rn << 16) | rd); // ORR Xd, XZR, Xn
}

void Arm64Encoder::movz_x(unsigned rd, std::uint16_t immediate, unsigned shift) {
    check_register(rd);
    if (shift != 0 && shift != 16 && shift != 32 && shift != 48)
        throw std::invalid_argument("MOVZ X shift must be 0, 16, 32 or 48");
    emit(0xd2800000u | ((shift / 16u) << 21) |
         (static_cast<std::uint32_t>(immediate) << 5) | rd);
}

void Arm64Encoder::movk_x(unsigned rd, std::uint16_t immediate, unsigned shift) {
    check_register(rd);
    if (shift != 0 && shift != 16 && shift != 32 && shift != 48)
        throw std::invalid_argument("MOVK X shift must be 0, 16, 32 or 48");
    emit(0xf2800000u | ((shift / 16u) << 21) |
         (static_cast<std::uint32_t>(immediate) << 5) | rd);
}

void Arm64Encoder::movk_w(unsigned rd, std::uint16_t immediate, unsigned shift) {
    check_register(rd);
    if (shift != 0 && shift != 16)
        throw std::invalid_argument("MOVK W shift must be 0 or 16");
    emit(0x72800000u | ((shift / 16u) << 21) |
         (static_cast<std::uint32_t>(immediate) << 5) | rd);
}

void Arm64Encoder::cmp_w(unsigned rn, unsigned rm) {
    check_register(rn); check_register(rm);
    emit(0x6b00001fu | (rm << 16) | (rn << 5));
}

void Arm64Encoder::ldr_w(unsigned rt, unsigned rn, unsigned byte_offset) {
    check_register(rt); check_register(rn);
    if ((byte_offset & 3u) != 0 || byte_offset > 16380u)
        throw std::invalid_argument("AArch64 LDR W offset must be aligned and in range");
    emit(0xb9400000u | ((byte_offset / 4u) << 10) | (rn << 5) | rt);
}

void Arm64Encoder::str_w(unsigned rt, unsigned rn, unsigned byte_offset) {
    check_register(rt); check_register(rn);
    if ((byte_offset & 3u) != 0 || byte_offset > 16380u)
        throw std::invalid_argument("AArch64 STR W offset must be aligned and in range");
    emit(0xb9000000u | ((byte_offset / 4u) << 10) | (rn << 5) | rt);
}

void Arm64Encoder::b(std::int32_t byte_offset) {
    check_branch_offset(byte_offset, 26);
    const auto imm26 = static_cast<std::uint32_t>(byte_offset / 4) & 0x03ffffffu;
    emit(0x14000000u | imm26);
}

void Arm64Encoder::b_cond(std::int32_t byte_offset, unsigned condition) {
    if (condition > 15)
        throw std::invalid_argument("invalid AArch64 condition code");
    check_branch_offset(byte_offset, 19);
    const auto imm19 = static_cast<std::uint32_t>(byte_offset / 4) & 0x7ffffu;
    emit(0x54000000u | (imm19 << 5) | condition);
}

void Arm64Encoder::patch_b(std::size_t instruction_index, std::int32_t byte_offset) {
    if (instruction_index >= words_.size())
        throw std::out_of_range("AArch64 instruction index out of range");
    if ((words_[instruction_index] & 0xfc000000u) != 0x14000000u)
        throw std::invalid_argument("instruction is not an unconditional B branch");
    check_branch_offset(byte_offset, 26);
    const auto imm26 = static_cast<std::uint32_t>(byte_offset / 4) & 0x03ffffffu;
    replace(instruction_index, 0x14000000u | imm26);
}

void Arm64Encoder::patch_b_cond(std::size_t instruction_index, std::int32_t byte_offset) {
    if (instruction_index >= words_.size())
        throw std::out_of_range("AArch64 instruction index out of range");
    const auto original = words_[instruction_index];
    if ((original & 0xff000010u) != 0x54000000u)
        throw std::invalid_argument("instruction is not a conditional B.cond branch");
    check_branch_offset(byte_offset, 19);
    const auto imm19 = static_cast<std::uint32_t>(byte_offset / 4) & 0x7ffffu;
    replace(instruction_index, (original & 0xff00001fu) | (imm19 << 5));
}

void Arm64Encoder::blr_x(unsigned rn) {
    check_register(rn);
    emit(0xd63f0000u | (rn << 5));
}

void Arm64Encoder::ret() {
    emit(0xd65f03c0u);
}

} // namespace nr360
