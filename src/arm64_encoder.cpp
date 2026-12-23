#include "nr360/arm64_encoder.hpp"

#include <stdexcept>

namespace nr360 {

void Arm64Encoder::check_register(unsigned reg) {
    if (reg > 31) throw std::invalid_argument("invalid AArch64 register");
}

void Arm64Encoder::emit(std::uint32_t instruction) {
    words_.push_back(instruction);
    bytes_.push_back(static_cast<std::uint8_t>(instruction));
    bytes_.push_back(static_cast<std::uint8_t>(instruction >> 8));
    bytes_.push_back(static_cast<std::uint8_t>(instruction >> 16));
    bytes_.push_back(static_cast<std::uint8_t>(instruction >> 24));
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

void Arm64Encoder::ret() {
    emit(0xd65f03c0u);
}

} // namespace nr360
