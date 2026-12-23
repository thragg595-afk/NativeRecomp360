#include "nr360/arm64_emitter.hpp"

#include <sstream>
#include <iomanip>
#include <unordered_map>
#include <vector>
#include <stdexcept>

namespace nr360 {
namespace {
void check_reg(unsigned reg) {
    if (reg > 31) throw std::invalid_argument("invalid PowerPC register");
}

void load_gpr(std::ostringstream& out, unsigned reg, const char* target) {
    check_reg(reg);
    out << "    ldr " << target << ", [x19, #" << (reg * 4) << "]\n";
}

void store_gpr(std::ostringstream& out, unsigned reg, const char* source) {
    check_reg(reg);
    out << "    str " << source << ", [x19, #" << (reg * 4) << "]\n";
}

void emit_immediate(std::ostringstream& out, const Instruction& i, const char* mnemonic,
                    bool shifted) {
    load_gpr(out, i.rt, "w9");
    out << "    mov w10, #" << static_cast<std::uint16_t>(i.immediate) << "\n";
    if (shifted) out << "    lsl w10, w10, #16\n";
    out << "    " << mnemonic << " w11, w9, w10\n";
    store_gpr(out, i.ra, "w11");
}
}

std::string emit_arm64(const Instruction& i) {
    std::ostringstream out;
    switch (i.op) {
    case Op::AddImmediate:
        if (i.ra == 0) out << "    mov w9, wzr\n";
        else load_gpr(out, i.ra, "w9");
        out << "    mov w10, #" << i.immediate << "\n"
            << "    add w11, w9, w10\n";
        store_gpr(out, i.rt, "w11");
        break;
    case Op::AddImmediateShifted:
        if (i.ra == 0) out << "    mov w9, wzr\n";
        else load_gpr(out, i.ra, "w9");
        out << "    mov w10, #" << i.immediate << "\n"
            << "    lsl w10, w10, #16\n"
            << "    add w11, w9, w10\n";
        store_gpr(out, i.rt, "w11");
        break;
    case Op::RotateLeftWordImmediateInsert: {
        load_gpr(out, i.rt, "w9");
        load_gpr(out, i.ra, "w10");
        if (i.shift == 0) out << "    mov w13, w9\n";
        else out << "    ror w13, w9, #" << (32u - i.shift) << "\n";
        const std::uint32_t mask = [&]() {
            std::uint32_t value = 0;
            for (unsigned bit = 0; bit < 32; ++bit) {
                const bool included = i.mask_begin <= i.mask_end
                    ? (bit >= i.mask_begin && bit <= i.mask_end)
                    : (bit >= i.mask_begin || bit <= i.mask_end);
                if (included) value |= (1u << (31u - bit));
            }
            return value;
        }();
        out << "    ldr w12, =" << mask << "\n"
            << "    and w13, w13, w12\n"
            << "    bic w10, w10, w12\n"
            << "    orr w11, w10, w13\n";
        store_gpr(out, i.ra, "w11");
        break;
    }
    case Op::RotateLeftWordImmediateMask:
        load_gpr(out, i.rt, "w9");
        if (i.shift == 0) out << "    mov w10, w9\n";
        else out << "    ror w10, w9, #" << (32u - i.shift) << "\n";
        out << "    mov w12, #" << [&]() {
            std::uint32_t mask = 0;
            for (unsigned bit = 0; bit < 32; ++bit) {
                const bool included = i.mask_begin <= i.mask_end
                    ? (bit >= i.mask_begin && bit <= i.mask_end)
                    : (bit >= i.mask_begin || bit <= i.mask_end);
                if (included) mask |= (1u << (31u - bit));
            }
            return mask;
        }() << "\n"
            << "    and w11, w10, w12\n";
        store_gpr(out, i.ra, "w11");
        break;
    case Op::MultiplyImmediate:
        load_gpr(out, i.ra, "w9");
        out << "    mov w10, #" << i.immediate << "\n"
            << "    mul w11, w9, w10\n";
        store_gpr(out, i.rt, "w11");
        break;
    case Op::OrImmediate: emit_immediate(out, i, "orr", false); break;
    case Op::OrImmediateShifted: emit_immediate(out, i, "orr", true); break;
    case Op::XorImmediate: emit_immediate(out, i, "eor", false); break;
    case Op::XorImmediateShifted: emit_immediate(out, i, "eor", true); break;
    case Op::Add:
        load_gpr(out, i.ra, "w9");
        load_gpr(out, i.rb, "w10");
        out << "    add w11, w9, w10\n";
        store_gpr(out, i.rt, "w11");
        break;
    case Op::SubtractFrom:
        load_gpr(out, i.rb, "w9");
        load_gpr(out, i.ra, "w10");
        out << "    sub w11, w9, w10\n";
        store_gpr(out, i.rt, "w11");
        break;
    case Op::MultiplyLowWord:
        load_gpr(out, i.ra, "w9");
        load_gpr(out, i.rb, "w10");
        out << "    mul w11, w9, w10\n";
        store_gpr(out, i.rt, "w11");
        break;
    case Op::Negate:
        load_gpr(out, i.ra, "w9");
        out << "    neg w11, w9\n";
        store_gpr(out, i.rt, "w11");
        break;
    case Op::ExtendSignHalfword:
        load_gpr(out, i.rt, "w9");
        out << "    sxth w11, w9\n";
        store_gpr(out, i.ra, "w11");
        break;
    case Op::ExtendSignByte:
        load_gpr(out, i.rt, "w9");
        out << "    sxtb w11, w9\n";
        store_gpr(out, i.ra, "w11");
        break;
    case Op::CountLeadingZerosWord:
        load_gpr(out, i.ra, "w9");
        out << "    clz w11, w9\n";
        store_gpr(out, i.rt, "w11");
        break;
    case Op::OrRegister:
        load_gpr(out, i.rt, "w9");
        load_gpr(out, i.rb, "w10");
        out << "    orr w11, w9, w10\n";
        store_gpr(out, i.ra, "w11");
        break;
    case Op::XorRegister:
        load_gpr(out, i.rt, "w9");
        load_gpr(out, i.rb, "w10");
        out << "    eor w11, w9, w10\n";
        store_gpr(out, i.ra, "w11");
        break;
    case Op::AndRegister:
        load_gpr(out, i.rt, "w9");
        load_gpr(out, i.rb, "w10");
        out << "    and w11, w9, w10\n";
        store_gpr(out, i.ra, "w11");
        break;
    case Op::NorRegister:
        load_gpr(out, i.rt, "w9");
        load_gpr(out, i.rb, "w10");
        out << "    orr w11, w9, w10\n"
            << "    mvn w11, w11\n";
        store_gpr(out, i.ra, "w11");
        break;
    case Op::CompareImmediate:
    case Op::CompareLogicalImmediate: {
        load_gpr(out, i.ra, "w9");
        const bool logical = i.op == Op::CompareLogicalImmediate;
        const auto immediate = logical
            ? static_cast<unsigned>(static_cast<std::uint16_t>(i.immediate))
            : static_cast<int>(i.immediate);
        out << "    mov w10, #" << immediate << "\n"
            << "    cmp w9, w10\n"
            << "    cset w11, " << (logical ? "lo" : "lt") << "\n"
            << "    cset w14, " << (logical ? "hi" : "gt") << "\n"
            << "    cset w15, eq\n"
            << "    lsl w11, w11, #3\n"
            << "    lsl w14, w14, #2\n"
            << "    lsl w15, w15, #1\n"
            << "    orr w11, w11, w14\n"
            << "    orr w11, w11, w15\n"
            << "    ldr w13, [x21]\n"
            << "    ubfx w13, w13, #31, #1\n"
            << "    orr w11, w11, w13\n"
            << "    ldr w12, [x20]\n"
            << "    bfi w12, w11, #" << (28u - 4u * i.crfd) << ", #4\n"
            << "    str w12, [x20]\n";
        break;
    }
    case Op::LoadWordZero:
    case Op::StoreWord: {
        if (i.ra == 0) out << "    mov w9, wzr\n";
        else load_gpr(out, i.ra, "w9");
        out << "    mov w10, #" << i.immediate << "\n"
            << "    add w12, w9, w10\n";
        if (i.op == Op::LoadWordZero) {
            out << "    ldr w11, [x22, w12, uxtw]\n";
            store_gpr(out, i.rt, "w11");
        } else {
            load_gpr(out, i.rt, "w11");
            out << "    str w11, [x22, w12, uxtw]\n";
        }
        break;
    }
    case Op::Branch:
    case Op::BranchConditional:
        throw std::runtime_error("ARM64 branch relocation is not implemented");
    case Op::Unsupported:
        throw std::runtime_error("cannot emit unsupported PowerPC instruction");
    }
    return out.str();
}

} // namespace nr360
