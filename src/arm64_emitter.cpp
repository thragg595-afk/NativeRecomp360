#include "nr360/arm64_emitter.hpp"

#include <sstream>
#include <stdexcept>

namespace nr360 {
namespace {
std::string w(unsigned reg) {
    if (reg > 31) throw std::invalid_argument("invalid PowerPC register");
    return reg == 0 ? "wzr" : "w" + std::to_string(reg);
}
}

std::string emit_arm64(const Instruction& i) {
    std::ostringstream out;
    switch (i.op) {
    case Op::AddImmediate:
        out << "    add " << w(i.rt) << ", " << (i.ra == 0 ? "wzr" : w(i.ra))
            << ", #" << i.immediate;
        break;
    case Op::AddImmediateShifted:
        out << "    mov w16, #" << i.immediate << "\n"
            << "    lsl w16, w16, #16\n"
            << "    add " << w(i.rt) << ", " << (i.ra == 0 ? "wzr" : w(i.ra)) << ", w16";
        break;
    case Op::Add:
        out << "    add " << w(i.rt) << ", " << w(i.ra) << ", " << w(i.rb);
        break;
    case Op::SubtractFrom:
        out << "    sub " << w(i.rt) << ", " << w(i.rb) << ", " << w(i.ra);
        break;
    case Op::OrRegister:
        out << "    orr " << w(i.ra) << ", " << w(i.rt) << ", " << w(i.rb);
        break;
    case Op::XorRegister:
        out << "    eor " << w(i.ra) << ", " << w(i.rt) << ", " << w(i.rb);
        break;
    case Op::AndRegister:
        out << "    and " << w(i.ra) << ", " << w(i.rt) << ", " << w(i.rb);
        break;
    case Op::OrImmediate:
        out << "    mov w16, #" << static_cast<std::uint16_t>(i.immediate) << "\n"
            << "    orr " << w(i.ra) << ", " << w(i.rt) << ", w16";
        break;
    case Op::LoadWordZero:
    case Op::StoreWord:
        throw std::runtime_error("ARM64 memory emission is not implemented yet");
    case Op::Branch:
        throw std::runtime_error("ARM64 branch relocation is not implemented yet");
    case Op::Unsupported:
        throw std::runtime_error("cannot emit unsupported PowerPC instruction");
    }
    out << "\n";
    return out.str();
}

} // namespace nr360
