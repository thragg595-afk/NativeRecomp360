#pragma once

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
    void ldr_w(unsigned rt, unsigned rn, unsigned byte_offset);
    void str_w(unsigned rt, unsigned rn, unsigned byte_offset);
    void ret();

    const std::vector<std::uint8_t>& bytes() const noexcept { return bytes_; }
    const std::vector<std::uint32_t>& words() const noexcept { return words_; }

private:
    void emit(std::uint32_t instruction);
    static void check_register(unsigned reg);
    std::vector<std::uint32_t> words_;
    std::vector<std::uint8_t> bytes_;
};

} // namespace nr360
