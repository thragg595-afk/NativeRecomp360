#include "nr360/ppc_decoder.hpp"

#include <sstream>

namespace nr360 {

Instruction decode_ppc(std::uint32_t word) {
    Instruction out{};
    out.raw = word;
    const auto opcode = static_cast<std::uint8_t>(word >> 26);

    switch (opcode) {
    case 14: // addi
    case 15: // addis
    case 24: // ori
        out.op = opcode == 14 ? Op::AddImmediate
                : opcode == 15 ? Op::AddImmediateShifted
                               : Op::OrImmediate;
        out.rt = static_cast<std::uint8_t>((word >> 21) & 0x1f);
        out.ra = static_cast<std::uint8_t>((word >> 16) & 0x1f);
        out.immediate = static_cast<std::int16_t>(word & 0xffff);
        break;
    case 18: { // b
        out.op = Op::Branch;
        std::int32_t displacement = static_cast<std::int32_t>(word & 0x03fffffc);
        if ((displacement & 0x02000000) != 0)
            displacement |= static_cast<std::int32_t>(0xfc000000);
        out.branch_target = static_cast<std::uint32_t>(displacement);
        out.absolute = (word & 2u) != 0;
        out.link = (word & 1u) != 0;
        break;
    }
    default:
        out.op = Op::Unsupported;
        break;
    }
    return out;
}

std::string describe(const Instruction& i) {
    std::ostringstream s;
    switch (i.op) {
    case Op::AddImmediate:
        s << "addi r" << unsigned(i.rt) << ", r" << unsigned(i.ra)
          << ", " << i.immediate;
        break;
    case Op::AddImmediateShifted:
        s << "addis r" << unsigned(i.rt) << ", r" << unsigned(i.ra)
          << ", " << i.immediate;
        break;
    case Op::OrImmediate:
        s << "ori r" << unsigned(i.rt) << ", r" << unsigned(i.ra)
          << ", " << static_cast<std::uint16_t>(i.immediate);
        break;
    case Op::Branch:
        s << "b " << i.branch_target << (i.absolute ? " (absolute)" : "")
          << (i.link ? " (link)" : "");
        break;
    case Op::Unsupported:
        s << "unsupported 0x" << std::hex << i.raw;
        break;
    }
    return s.str();
}

} // namespace nr360
