#include "nr360/ppc_decoder.hpp"

#include <sstream>

namespace nr360 {

Instruction decode_ppc(std::uint32_t word) {
    Instruction out{};
    out.raw = word;
    const auto opcode = static_cast<std::uint8_t>(word >> 26);
    out.rt = static_cast<std::uint8_t>((word >> 21) & 0x1f);
    out.ra = static_cast<std::uint8_t>((word >> 16) & 0x1f);
    out.rb = static_cast<std::uint8_t>((word >> 11) & 0x1f);

    switch (opcode) {
    case 10: // cmpli (32-bit L field must be zero for this interpreter)
    case 11: // cmpi
        if ((word & (1u << 21)) != 0) break;
        out.op = opcode == 10 ? Op::CompareLogicalImmediate : Op::CompareImmediate;
        out.crfd = static_cast<std::uint8_t>((word >> 23) & 7);
        out.ra = static_cast<std::uint8_t>((word >> 16) & 0x1f);
        out.immediate = static_cast<std::int16_t>(word & 0xffff);
        break;
    case 28: // andi. (always records CR0)
    case 29: // andis. (always records CR0)
        out.op = opcode == 28 ? Op::AndImmediate : Op::AndImmediateShifted;
        out.immediate = static_cast<std::int16_t>(word & 0xffff);
        break;
    case 20: // rlwimi
        out.op = Op::RotateLeftWordImmediateInsert;
        out.shift = static_cast<std::uint8_t>((word >> 11) & 0x1f);
        out.mask_begin = static_cast<std::uint8_t>((word >> 6) & 0x1f);
        out.mask_end = static_cast<std::uint8_t>((word >> 1) & 0x1f);
        out.record = (word & 1u) != 0;
        break;
    case 23: // rlwnm
        out.op = Op::RotateLeftWordRegisterMask;
        out.mask_begin = static_cast<std::uint8_t>((word >> 6) & 0x1f);
        out.mask_end = static_cast<std::uint8_t>((word >> 1) & 0x1f);
        out.record = (word & 1u) != 0;
        break;
    case 21: // rlwinm
        out.op = Op::RotateLeftWordImmediateMask;
        out.shift = static_cast<std::uint8_t>((word >> 11) & 0x1f);
        out.mask_begin = static_cast<std::uint8_t>((word >> 6) & 0x1f);
        out.mask_end = static_cast<std::uint8_t>((word >> 1) & 0x1f);
        out.record = (word & 1u) != 0;
        break;
    case 8: // subfic
        out.op = Op::SubtractFromImmediateCarry;
        out.immediate = static_cast<std::int16_t>(word & 0xffff);
        break;
    case 12: case 13: // addic / addic.
        out.op = opcode == 12 ? Op::AddImmediateCarry : Op::AddImmediateCarryRecord;
        out.immediate = static_cast<std::int16_t>(word & 0xffff);
        break;
    case 7: // mulli
        out.op = Op::MultiplyImmediate;
        out.immediate = static_cast<std::int16_t>(word & 0xffff);
        break;
    case 14: case 15: case 24: case 25: case 26: case 27: case 32: case 34: case 36: case 38: case 40: case 42: case 44:
        switch (opcode) {
        case 14: out.op = Op::AddImmediate; break;
        case 15: out.op = Op::AddImmediateShifted; break;
        case 24: out.op = Op::OrImmediate; break;
        case 25: out.op = Op::OrImmediateShifted; break;
        case 26: out.op = Op::XorImmediate; break;
        case 27: out.op = Op::XorImmediateShifted; break;
        case 32: out.op = Op::LoadWordZero; break;
        case 34: out.op = Op::LoadByteZero; break;
        case 36: out.op = Op::StoreWord; break;
        case 38: out.op = Op::StoreByte; break;
        case 40: out.op = Op::LoadHalfwordZero; break;
        case 42: out.op = Op::LoadHalfwordAlgebraic; break;
        default: out.op = Op::StoreHalfword; break;
        }
        out.immediate = static_cast<std::int16_t>(word & 0xffff);
        break;
    case 16: { // bc
        out.op = Op::BranchConditional;
        out.branch_options = static_cast<std::uint8_t>((word >> 21) & 0x1f);
        out.condition_bit = static_cast<std::uint8_t>((word >> 16) & 0x1f);
        std::int32_t displacement = static_cast<std::int32_t>(word & 0x0000fffcu);
        if ((displacement & 0x00008000) != 0)
            displacement |= static_cast<std::int32_t>(0xffff0000);
        out.branch_target = static_cast<std::uint32_t>(displacement);
        out.absolute = (word & 2u) != 0;
        out.link = (word & 1u) != 0;
        break;
    }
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
    case 31: {
        const auto xo_full = static_cast<std::uint16_t>((word >> 1) & 0x3ff);
        const auto xo_low = static_cast<std::uint16_t>(xo_full & 0x1ffu);
        // OE occupies the high XO bit only for arithmetic X-form families.
        // For all other instructions that bit is part of the actual XO
        // (for example srw=536, bcctr=528, extsh=922).
        const bool oe_family = xo_low == 8 || xo_low == 10 || xo_low == 40 ||
            xo_low == 104 || xo_low == 136 || xo_low == 138 ||
            xo_low == 202 || xo_low == 234 || xo_low == 235 || xo_low == 266;
        out.overflow = (xo_full & 0x200u) != 0 && oe_family;
        const auto xo = out.overflow ? xo_low : xo_full;
        switch (xo) {
        case 19: // mfcr
            out.op = Op::MoveFromConditionRegister;
            break;
        case 144: // mtcrf
            if ((word & (1u << 20)) == 0) {
                out.op = Op::MoveToConditionRegister;
                out.cr_mask = static_cast<std::uint8_t>((word >> 12) & 0xffu);
            }
            break;
        case 0: // cmpw (32-bit compare)
        case 32: // cmplw (32-bit logical compare)
            if ((word & (1u << 21)) == 0) {
                out.op = xo == 0 ? Op::CompareRegister : Op::CompareLogicalRegister;
                out.crfd = static_cast<std::uint8_t>((word >> 23) & 7u);
            }
            break;
        case 339: { // mfspr: only LR and CTR are currently modeled
            const auto spr = static_cast<std::uint16_t>(((word >> 16) & 0x1fu) | ((word >> 6) & 0x3e0u));
            if (spr == 8) out.op = Op::MoveFromLinkRegister;
            else if (spr == 9) out.op = Op::MoveFromCountRegister;
            break;
        }
        case 467: { // mtspr: only LR and CTR are currently modeled
            const auto spr = static_cast<std::uint16_t>(((word >> 16) & 0x1fu) | ((word >> 6) & 0x3e0u));
            if (spr == 8) out.op = Op::MoveToLinkRegister;
            else if (spr == 9) out.op = Op::MoveToCountRegister;
            break;
        }
        case 16: // bclr
            out.op = Op::BranchConditionalToLinkRegister;
            out.branch_options = static_cast<std::uint8_t>((word >> 21) & 0x1fu);
            out.condition_bit = static_cast<std::uint8_t>((word >> 16) & 0x1fu);
            break;
        case 528: // bcctr
            out.op = Op::BranchConditionalToCountRegister;
            out.branch_options = static_cast<std::uint8_t>((word >> 21) & 0x1fu);
            out.condition_bit = static_cast<std::uint8_t>((word >> 16) & 0x1fu);
            break;
        case 87: out.op = Op::LoadByteZeroIndexed; break;   // lbzx
        case 279: out.op = Op::LoadHalfwordZeroIndexed; break; // lhzx
        case 343: out.op = Op::LoadHalfwordAlgebraicIndexed; break; // lhax
        case 23: out.op = Op::LoadWordZeroIndexed; break;    // lwzx
        case 215: out.op = Op::StoreByteIndexed; break;      // stbx
        case 407: out.op = Op::StoreHalfwordIndexed; break;  // sthx
        case 151: out.op = Op::StoreWordIndexed; break;      // stwx
        case 10: out.op = Op::AddCarry; break; // addc
        case 138: out.op = Op::AddExtended; break; // adde
        case 8: out.op = Op::SubtractFromCarry; break; // subfc
        case 136: out.op = Op::SubtractFromExtended; break; // subfe
        case 202: out.op = Op::AddZeroExtended; break; // addze
        case 234: out.op = Op::AddMinusOneExtended; break; // addme
        case 266: out.op = Op::Add; break;
        case 40: out.op = Op::SubtractFrom; break;
        case 235: out.op = Op::MultiplyLowWord; break;
        case 24: out.op = Op::ShiftLeftWord; break; // slw
        case 536: out.op = Op::ShiftRightWord; break; // srw
        case 104: out.op = Op::Negate; break;
        case 922: out.op = Op::ExtendSignHalfword; break;
        case 954: out.op = Op::ExtendSignByte; break;
        case 26: out.op = Op::CountLeadingZerosWord; break;
        case 444: out.op = Op::OrRegister; break;
        case 316: out.op = Op::XorRegister; break;
        case 28: out.op = Op::AndRegister; break;
        case 124: out.op = Op::NorRegister; break;
        case 284: out.op = Op::EquivalenceRegister; break;
        case 476: out.op = Op::NandRegister; break;
        case 60: out.op = Op::AndComplementRegister; break;
        case 412: out.op = Op::OrComplementRegister; break;
        default: out.op = Op::Unsupported; break;
        }
        if (out.op == Op::BranchConditionalToLinkRegister ||
            out.op == Op::BranchConditionalToCountRegister)
            out.link = (word & 1u) != 0;
        switch (out.op) {
        case Op::Add: case Op::AddCarry: case Op::AddExtended: case Op::SubtractFromCarry: case Op::SubtractFromExtended: case Op::AddZeroExtended: case Op::AddMinusOneExtended: case Op::SubtractFrom: case Op::MultiplyLowWord: case Op::ShiftLeftWord: case Op::ShiftRightWord: case Op::Negate:
        case Op::ExtendSignHalfword: case Op::ExtendSignByte: case Op::CountLeadingZerosWord:
        case Op::OrRegister: case Op::XorRegister: case Op::AndRegister: case Op::NorRegister:
        case Op::EquivalenceRegister: case Op::NandRegister:
        case Op::AndComplementRegister: case Op::OrComplementRegister:
            out.record = (word & 1u) != 0;
            break;
        default: break;
        }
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
    case Op::ShiftLeftWord: s << "slw r" << unsigned(i.ra) << ", r" << unsigned(i.rt) << ", r" << unsigned(i.rb); break;
    case Op::ShiftRightWord: s << "srw r" << unsigned(i.ra) << ", r" << unsigned(i.rt) << ", r" << unsigned(i.rb); break;
    case Op::CompareImmediate:
        s << "cmpwi cr" << unsigned(i.crfd) << ", r" << unsigned(i.ra) << ", " << i.immediate; break;
    case Op::CompareLogicalImmediate:
        s << "cmplwi cr" << unsigned(i.crfd) << ", r" << unsigned(i.ra) << ", " << static_cast<std::uint16_t>(i.immediate); break;
    case Op::CompareRegister:
        s << "cmpw cr" << unsigned(i.crfd) << ", r" << unsigned(i.ra) << ", r" << unsigned(i.rb); break;
    case Op::CompareLogicalRegister:
        s << "cmplw cr" << unsigned(i.crfd) << ", r" << unsigned(i.ra) << ", r" << unsigned(i.rb); break;
    case Op::SubtractFromImmediateCarry: s << "subfic r" << unsigned(i.rt) << ", r" << unsigned(i.ra) << ", " << i.immediate; break;
    case Op::AddImmediateCarry: s << "addic r" << unsigned(i.rt) << ", r" << unsigned(i.ra) << ", " << i.immediate; break;
    case Op::AddImmediateCarryRecord: s << "addic. r" << unsigned(i.rt) << ", r" << unsigned(i.ra) << ", " << i.immediate; break;
    case Op::AddImmediate: s << "addi r" << unsigned(i.rt) << ", r" << unsigned(i.ra) << ", " << i.immediate; break;
    case Op::AddImmediateShifted: s << "addis r" << unsigned(i.rt) << ", r" << unsigned(i.ra) << ", " << i.immediate; break;
    case Op::RotateLeftWordImmediateInsert:
        s << "rlwimi r" << unsigned(i.ra) << ", r" << unsigned(i.rt) << ", " << unsigned(i.shift) << ", " << unsigned(i.mask_begin) << ", " << unsigned(i.mask_end); break;
    case Op::RotateLeftWordRegisterMask:
        s << "rlwnm r" << unsigned(i.ra) << ", r" << unsigned(i.rt) << ", r" << unsigned(i.rb) << ", " << unsigned(i.mask_begin) << ", " << unsigned(i.mask_end); break;
    case Op::RotateLeftWordImmediateMask:
        s << "rlwinm r" << unsigned(i.ra) << ", r" << unsigned(i.rt) << ", " << unsigned(i.shift) << ", " << unsigned(i.mask_begin) << ", " << unsigned(i.mask_end); break;
    case Op::MultiplyImmediate: s << "mulli r" << unsigned(i.rt) << ", r" << unsigned(i.ra) << ", " << i.immediate; break;
    case Op::OrImmediate: s << "ori r" << unsigned(i.ra) << ", r" << unsigned(i.rt) << ", " << static_cast<std::uint16_t>(i.immediate); break;
    case Op::OrImmediateShifted: s << "oris r" << unsigned(i.ra) << ", r" << unsigned(i.rt) << ", " << static_cast<std::uint16_t>(i.immediate); break;
    case Op::XorImmediate: s << "xori r" << unsigned(i.ra) << ", r" << unsigned(i.rt) << ", " << static_cast<std::uint16_t>(i.immediate); break;
    case Op::XorImmediateShifted: s << "xoris r" << unsigned(i.ra) << ", r" << unsigned(i.rt) << ", " << static_cast<std::uint16_t>(i.immediate); break;
    case Op::AndImmediate: s << "andi. r" << unsigned(i.ra) << ", r" << unsigned(i.rt) << ", " << static_cast<std::uint16_t>(i.immediate); break;
    case Op::AndImmediateShifted: s << "andis. r" << unsigned(i.ra) << ", r" << unsigned(i.rt) << ", " << static_cast<std::uint16_t>(i.immediate); break;
    case Op::LoadByteZero: s << "lbz r" << unsigned(i.rt) << ", " << i.immediate << "(r" << unsigned(i.ra) << ")"; break;
    case Op::LoadHalfwordZero: s << "lhz r" << unsigned(i.rt) << ", " << i.immediate << "(r" << unsigned(i.ra) << ")"; break;
    case Op::LoadHalfwordAlgebraic: s << "lha r" << unsigned(i.rt) << ", " << i.immediate << "(r" << unsigned(i.ra) << ")"; break;
    case Op::StoreByte: s << "stb r" << unsigned(i.rt) << ", " << i.immediate << "(r" << unsigned(i.ra) << ")"; break;
    case Op::StoreHalfword: s << "sth r" << unsigned(i.rt) << ", " << i.immediate << "(r" << unsigned(i.ra) << ")"; break;
    case Op::LoadWordZero: s << "lwz r" << unsigned(i.rt) << ", " << i.immediate << "(r" << unsigned(i.ra) << ")"; break;
    case Op::LoadByteZeroIndexed: s << "lbzx r" << unsigned(i.rt) << ", r" << unsigned(i.ra) << ", r" << unsigned(i.rb); break;
    case Op::LoadHalfwordZeroIndexed: s << "lhzx r" << unsigned(i.rt) << ", r" << unsigned(i.ra) << ", r" << unsigned(i.rb); break;
    case Op::LoadHalfwordAlgebraicIndexed: s << "lhax r" << unsigned(i.rt) << ", r" << unsigned(i.ra) << ", r" << unsigned(i.rb); break;
    case Op::LoadWordZeroIndexed: s << "lwzx r" << unsigned(i.rt) << ", r" << unsigned(i.ra) << ", r" << unsigned(i.rb); break;
    case Op::StoreByteIndexed: s << "stbx r" << unsigned(i.rt) << ", r" << unsigned(i.ra) << ", r" << unsigned(i.rb); break;
    case Op::StoreHalfwordIndexed: s << "sthx r" << unsigned(i.rt) << ", r" << unsigned(i.ra) << ", r" << unsigned(i.rb); break;
    case Op::StoreWordIndexed: s << "stwx r" << unsigned(i.rt) << ", r" << unsigned(i.ra) << ", r" << unsigned(i.rb); break;
    case Op::StoreWord: s << "stw r" << unsigned(i.rt) << ", " << i.immediate << "(r" << unsigned(i.ra) << ")"; break;
    case Op::MoveFromLinkRegister: s << "mflr r" << unsigned(i.rt); break;
    case Op::MoveToLinkRegister: s << "mtlr r" << unsigned(i.rt); break;
    case Op::MoveFromCountRegister: s << "mfctr r" << unsigned(i.rt); break;
    case Op::MoveToCountRegister: s << "mtctr r" << unsigned(i.rt); break;
    case Op::MoveFromConditionRegister: s << "mfcr r" << unsigned(i.rt); break;
    case Op::MoveToConditionRegister: s << "mtcrf 0x" << std::hex << unsigned(i.cr_mask) << ", r" << std::dec << unsigned(i.rt); break;
    case Op::AddCarry: s << "addc r" << unsigned(i.rt) << ", r" << unsigned(i.ra) << ", r" << unsigned(i.rb); break;
    case Op::AddExtended: s << "adde r" << unsigned(i.rt) << ", r" << unsigned(i.ra) << ", r" << unsigned(i.rb); break;
    case Op::SubtractFromCarry: s << "subfc r" << unsigned(i.rt) << ", r" << unsigned(i.ra) << ", r" << unsigned(i.rb); break;
    case Op::SubtractFromExtended: s << "subfe r" << unsigned(i.rt) << ", r" << unsigned(i.ra) << ", r" << unsigned(i.rb); break;
    case Op::AddZeroExtended: s << "addze r" << unsigned(i.rt) << ", r" << unsigned(i.ra); break;
    case Op::AddMinusOneExtended: s << "addme r" << unsigned(i.rt) << ", r" << unsigned(i.ra); break;
    case Op::Add: s << (i.overflow ? "addo" : "add") << (i.record ? "." : "") << " r" << unsigned(i.rt) << ", r" << unsigned(i.ra) << ", r" << unsigned(i.rb); break;
    case Op::SubtractFrom: s << "subf r" << unsigned(i.rt) << ", r" << unsigned(i.ra) << ", r" << unsigned(i.rb); break;
    case Op::MultiplyLowWord: s << "mullw r" << unsigned(i.rt) << ", r" << unsigned(i.ra) << ", r" << unsigned(i.rb); break;
    case Op::Negate: s << "neg r" << unsigned(i.rt) << ", r" << unsigned(i.ra); break;
    case Op::ExtendSignHalfword: s << "extsh r" << unsigned(i.ra) << ", r" << unsigned(i.rt); break;
    case Op::ExtendSignByte: s << "extsb r" << unsigned(i.ra) << ", r" << unsigned(i.rt); break;
    case Op::CountLeadingZerosWord: s << "cntlzw r" << unsigned(i.ra) << ", r" << unsigned(i.rt); break;
    case Op::OrRegister: s << "or r" << unsigned(i.ra) << ", r" << unsigned(i.rt) << ", r" << unsigned(i.rb); break;
    case Op::XorRegister: s << "xor r" << unsigned(i.ra) << ", r" << unsigned(i.rt) << ", r" << unsigned(i.rb); break;
    case Op::AndRegister: s << "and r" << unsigned(i.ra) << ", r" << unsigned(i.rt) << ", r" << unsigned(i.rb); break;
    case Op::EquivalenceRegister: s << "eqv r" << unsigned(i.ra) << ", r" << unsigned(i.rt) << ", r" << unsigned(i.rb); break;
    case Op::NandRegister: s << "nand r" << unsigned(i.ra) << ", r" << unsigned(i.rt) << ", r" << unsigned(i.rb); break;
    case Op::AndComplementRegister: s << "andc r" << unsigned(i.ra) << ", r" << unsigned(i.rt) << ", r" << unsigned(i.rb); break;
    case Op::OrComplementRegister: s << "orc r" << unsigned(i.ra) << ", r" << unsigned(i.rt) << ", r" << unsigned(i.rb); break;
    case Op::NorRegister: s << "nor r" << unsigned(i.ra) << ", r" << unsigned(i.rt) << ", r" << unsigned(i.rb); break;
    case Op::Branch: s << "b " << i.branch_target << (i.absolute ? " (absolute)" : "") << (i.link ? " (link)" : ""); break;
    case Op::BranchConditional: s << "bc " << unsigned(i.branch_options) << ", " << unsigned(i.condition_bit) << ", " << i.branch_target; break;
    case Op::BranchConditionalToLinkRegister: s << "bclr " << unsigned(i.branch_options) << ", " << unsigned(i.condition_bit); break;
    case Op::BranchConditionalToCountRegister: s << "bcctr " << unsigned(i.branch_options) << ", " << unsigned(i.condition_bit); break;
    case Op::Unsupported: s << "unsupported 0x" << std::hex << i.raw; break;
    }
    return s.str();
}

} // namespace nr360
