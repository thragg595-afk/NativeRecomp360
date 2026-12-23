#include "nr360/arm64_emitter.hpp"

#include <sstream>
#include <iomanip>
#include <unordered_map>
#include <vector>
#include <limits>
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

void emit_record_cr0(std::ostringstream& out) {
    out << "    cmp w11, wzr\n"
        << "    cset w12, lt\n"
        << "    cset w13, gt\n"
        << "    cset w14, eq\n"
        << "    lsl w12, w12, #3\n"
        << "    lsl w13, w13, #2\n"
        << "    lsl w14, w14, #1\n"
        << "    orr w12, w12, w13\n"
        << "    orr w12, w12, w14\n"
        << "    ldr w15, [x21]\n"
        << "    ubfx w15, w15, #31, #1\n"
        << "    orr w12, w12, w15\n"
        << "    ldr w15, [x20]\n"
        << "    bfi w15, w12, #28, #4\n"
        << "    str w15, [x20]\n";
}
void emit_immediate(std::ostringstream& out, const Instruction& i, const char* mnemonic,
                    bool shifted) {
    load_gpr(out, i.rt, "w9");
    out << "    ldr w10, =" << static_cast<std::uint16_t>(i.immediate) << "\n";
    if (shifted) out << "    lsl w10, w10, #16\n";
    out << "    " << mnemonic << " w11, w9, w10\n";
    store_gpr(out, i.ra, "w11");
}
}

std::string emit_arm64(const Instruction& i) {
    if (i.overflow)
        throw std::runtime_error("OE arithmetic is not supported by the assembly text emitter");
    if (i.record && (i.op == Op::RotateLeftWordImmediateInsert ||
                     i.op == Op::RotateLeftWordImmediateMask))
        throw std::runtime_error("record-form rotate is not supported by the assembly text emitter");
    std::ostringstream out;
    switch (i.op) {
    case Op::AddImmediate:
        if (i.ra == 0) out << "    mov w9, wzr\n";
        else load_gpr(out, i.ra, "w9");
        out << "    ldr w10, =" << i.immediate << "\n"
            << "    add w11, w9, w10\n";
        store_gpr(out, i.rt, "w11");
        break;
    case Op::SubtractFromImmediateCarry:
        out << "    ldr w9, =" << i.immediate << "\n";
        load_gpr(out, i.ra, "w10");
        out << "    subs w11, w9, w10\n"
            << "    cset w12, hs\n"
            << "    ldr w13, [x21]\n"
            << "    bfi w13, w12, #29, #1\n"
            << "    str w13, [x21]\n";
        store_gpr(out, i.rt, "w11");
        break;
    case Op::AddImmediateCarry:
    case Op::AddImmediateCarryRecord:
        load_gpr(out, i.ra, "w9");
        out << "    ldr w10, =" << i.immediate << "\n"
            << "    adds w11, w9, w10\n"
            << "    cset w12, hs\n"
            << "    ldr w13, [x21]\n"
            << "    bfi w13, w12, #29, #1\n"
            << "    str w13, [x21]\n";
        store_gpr(out, i.rt, "w11");
        if (i.op == Op::AddImmediateCarryRecord) emit_record_cr0(out);
        break;
    case Op::AddImmediateShifted:
        if (i.ra == 0) out << "    mov w9, wzr\n";
        else load_gpr(out, i.ra, "w9");
        out << "    ldr w10, =" << i.immediate << "\n"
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
        out << "    ldr w12, =" << [&]() {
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
        out << "    ldr w10, =" << i.immediate << "\n"
            << "    mul w11, w9, w10\n";
        store_gpr(out, i.rt, "w11");
        break;
    case Op::OrImmediate: emit_immediate(out, i, "orr", false); break;
    case Op::OrImmediateShifted: emit_immediate(out, i, "orr", true); break;
    case Op::XorImmediate: emit_immediate(out, i, "eor", false); break;
    case Op::XorImmediateShifted: emit_immediate(out, i, "eor", true); break;
    case Op::AndImmediate:
    case Op::AndImmediateShifted: {
        load_gpr(out, i.rt, "w9");
        out << "    ldr w10, =" << static_cast<std::uint16_t>(i.immediate) << "\n";
        if (i.op == Op::AndImmediateShifted) out << "    lsl w10, w10, #16\n";
        out << "    and w11, w9, w10\n";
        store_gpr(out, i.ra, "w11");
        out << "    cmp w11, wzr\n"
            << "    cset w12, lt\n"
            << "    cset w13, gt\n"
            << "    cset w14, eq\n"
            << "    lsl w12, w12, #3\n"
            << "    lsl w13, w13, #2\n"
            << "    lsl w14, w14, #1\n"
            << "    orr w12, w12, w13\n"
            << "    orr w12, w12, w14\n"
            << "    ldr w15, [x21]\n"
            << "    ubfx w15, w15, #31, #1\n"
            << "    orr w12, w12, w15\n"
            << "    ldr w15, [x20]\n"
            << "    bfi w15, w12, #28, #4\n"
            << "    str w15, [x20]\n";
        break;
    }
    case Op::MoveFromLinkRegister:
        out << "    ldr w11, [x23]\n";
        store_gpr(out, i.rt, "w11");
        break;
    case Op::MoveToLinkRegister:
        load_gpr(out, i.rt, "w11");
        out << "    str w11, [x23]\n";
        break;
    case Op::MoveFromCountRegister:
        out << "    ldr w11, [x24]\n";
        store_gpr(out, i.rt, "w11");
        break;
    case Op::MoveToCountRegister:
        load_gpr(out, i.rt, "w11");
        out << "    str w11, [x24]\n";
        break;
    case Op::AddZeroExtended:
        load_gpr(out, i.ra, "w9");
        out << "    ldr w10, [x21]\n"
            << "    ubfx w10, w10, #29, #1\n"
            << "    adds w11, w9, w10\n"
            << "    cset w12, hs\n"
            << "    ldr w13, [x21]\n"
            << "    bfi w13, w12, #29, #1\n"
            << "    str w13, [x21]\n";
        store_gpr(out, i.rt, "w11");
        if (i.record) emit_record_cr0(out);
        break;
    case Op::AddMinusOneExtended:
        load_gpr(out, i.ra, "w9");
        out << "    ldr w10, [x21]\n"
            << "    ubfx w10, w10, #29, #1\n"
            << "    eor w10, w10, #1\n"
            << "    subs w11, w9, w10\n"
            << "    cset w12, hs\n"
            << "    ldr w13, [x21]\n"
            << "    bfi w13, w12, #29, #1\n"
            << "    str w13, [x21]\n";
        store_gpr(out, i.rt, "w11");
        if (i.record) emit_record_cr0(out);
        break;
    case Op::Add:
        load_gpr(out, i.ra, "w9");
        load_gpr(out, i.rb, "w10");
        out << "    add w11, w9, w10\n";
        store_gpr(out, i.rt, "w11");
        if (i.record) emit_record_cr0(out);
        break;
    case Op::SubtractFrom:
        load_gpr(out, i.rb, "w9");
        load_gpr(out, i.ra, "w10");
        out << "    sub w11, w9, w10\n";
        store_gpr(out, i.rt, "w11");
        if (i.record) emit_record_cr0(out);
        break;
    case Op::MultiplyLowWord:
        load_gpr(out, i.ra, "w9");
        load_gpr(out, i.rb, "w10");
        out << "    mul w11, w9, w10\n";
        store_gpr(out, i.rt, "w11");
        if (i.record) emit_record_cr0(out);
        break;
    case Op::Negate:
        load_gpr(out, i.ra, "w9");
        out << "    neg w11, w9\n";
        store_gpr(out, i.rt, "w11");
        if (i.record) emit_record_cr0(out);
        break;
    case Op::ExtendSignHalfword:
        load_gpr(out, i.rt, "w9");
        out << "    sxth w11, w9\n";
        store_gpr(out, i.ra, "w11");
        if (i.record) emit_record_cr0(out);
        break;
    case Op::ExtendSignByte:
        load_gpr(out, i.rt, "w9");
        out << "    sxtb w11, w9\n";
        store_gpr(out, i.ra, "w11");
        if (i.record) emit_record_cr0(out);
        break;
    case Op::CountLeadingZerosWord:
        load_gpr(out, i.rt, "w9");
        out << "    clz w11, w9\n";
        store_gpr(out, i.ra, "w11");
        if (i.record) emit_record_cr0(out);
        break;
    case Op::OrRegister:
        load_gpr(out, i.rt, "w9");
        load_gpr(out, i.rb, "w10");
        out << "    orr w11, w9, w10\n";
        store_gpr(out, i.ra, "w11");
        if (i.record) emit_record_cr0(out);
        break;
    case Op::XorRegister:
        load_gpr(out, i.rt, "w9");
        load_gpr(out, i.rb, "w10");
        out << "    eor w11, w9, w10\n";
        store_gpr(out, i.ra, "w11");
        if (i.record) emit_record_cr0(out);
        break;
    case Op::AndRegister:
        load_gpr(out, i.rt, "w9");
        load_gpr(out, i.rb, "w10");
        out << "    and w11, w9, w10\n";
        store_gpr(out, i.ra, "w11");
        if (i.record) emit_record_cr0(out);
        break;
    case Op::NorRegister:
        load_gpr(out, i.rt, "w9");
        load_gpr(out, i.rb, "w10");
        out << "    orr w11, w9, w10\n"
            << "    mvn w11, w11\n";
        store_gpr(out, i.ra, "w11");
        if (i.record) emit_record_cr0(out);
        break;
    case Op::CompareImmediate:
    case Op::CompareLogicalImmediate: {
        load_gpr(out, i.ra, "w9");
        const bool logical = i.op == Op::CompareLogicalImmediate;
        if (logical)
            out << "    ldr w10, =" << static_cast<unsigned>(static_cast<std::uint16_t>(i.immediate)) << "\n";
        else
            out << "    ldr w10, =" << static_cast<int>(i.immediate) << "\n";
        out << "    cmp w9, w10\n"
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
    case Op::LoadByteZeroIndexed:
    case Op::LoadHalfwordZeroIndexed:
    case Op::LoadHalfwordAlgebraicIndexed:
    case Op::LoadWordZeroIndexed:
    case Op::StoreByteIndexed:
    case Op::StoreHalfwordIndexed:
    case Op::StoreWordIndexed: {
        if (i.ra == 0) out << "    mov w9, wzr\n";
        else load_gpr(out, i.ra, "w9");
        load_gpr(out, i.rb, "w10");
        out << "    add w12, w9, w10\n";
        if (i.op == Op::LoadByteZeroIndexed) {
            out << "    ldrb w11, [x22, w12, uxtw]\n";
            store_gpr(out, i.rt, "w11");
        } else if (i.op == Op::LoadHalfwordZeroIndexed || i.op == Op::LoadHalfwordAlgebraicIndexed) {
            out << "    ldrh w11, [x22, w12, uxtw]\n    rev16 w11, w11\n";
            if (i.op == Op::LoadHalfwordAlgebraicIndexed) out << "    sxth w11, w11\n";
            store_gpr(out, i.rt, "w11");
        } else if (i.op == Op::LoadWordZeroIndexed) {
            out << "    ldr w11, [x22, w12, uxtw]\n    rev w11, w11\n";
            store_gpr(out, i.rt, "w11");
        } else {
            load_gpr(out, i.rt, "w11");
            if (i.op == Op::StoreHalfwordIndexed) out << "    rev16 w11, w11\n";
            if (i.op == Op::StoreWordIndexed) out << "    rev w11, w11\n";
            const char* mnemonic = i.op == Op::StoreByteIndexed ? "strb" : (i.op == Op::StoreHalfwordIndexed ? "strh" : "str");
            out << "    " << mnemonic << " w11, [x22, w12, uxtw]\n";
        }
        break;
    }
    case Op::LoadByteZero:
    case Op::LoadHalfwordZero:
    case Op::LoadHalfwordAlgebraic:
    case Op::LoadWordZero:
    case Op::StoreByte:
    case Op::StoreHalfword:
    case Op::StoreWord: {
        if (i.ra == 0) out << "    mov w9, wzr\n";
        else load_gpr(out, i.ra, "w9");
        out << "    ldr w10, =" << i.immediate << "\n"
            << "    add w12, w9, w10\n";
        if (i.op == Op::LoadByteZero) {
            out << "    ldrb w11, [x22, w12, uxtw]\n";
            store_gpr(out, i.rt, "w11");
        } else if (i.op == Op::LoadHalfwordZero || i.op == Op::LoadHalfwordAlgebraic) {
            out << "    ldrh w11, [x22, w12, uxtw]\n"
                << "    rev16 w11, w11\n";
            if (i.op == Op::LoadHalfwordAlgebraic) out << "    sxth w11, w11\n";
            store_gpr(out, i.rt, "w11");
        } else if (i.op == Op::LoadWordZero) {
            out << "    ldr w11, [x22, w12, uxtw]\n"
                << "    rev w11, w11\n";
            store_gpr(out, i.rt, "w11");
        } else {
            load_gpr(out, i.rt, "w11");
            if (i.op == Op::StoreHalfword) out << "    rev16 w11, w11\n";
            if (i.op == Op::StoreWord) out << "    rev w11, w11\n";
            const char* mnemonic = i.op == Op::StoreByte ? "strb" : (i.op == Op::StoreHalfword ? "strh" : "str");
            out << "    " << mnemonic << " w11, [x22, w12, uxtw]\n";
        }
        break;
    }
    case Op::Branch:
    case Op::BranchConditional:
    case Op::BranchConditionalToLinkRegister:
    case Op::BranchConditionalToCountRegister:
        throw std::runtime_error("branch emission requires emit_arm64_block or a runtime dispatcher");
    case Op::Unsupported:
        throw std::runtime_error("cannot emit unsupported PowerPC instruction");
    default:
        throw std::runtime_error("PowerPC operation is not supported by the assembly text emitter: " +
                                 describe(i));
    }
    return out.str();
}



namespace {
std::string block_label(std::uint32_t address) {
    std::ostringstream name;
    name << ".Lnr360_guest_" << std::hex << std::setw(8) << std::setfill('0') << address;
    return name.str();
}
std::string external_block_symbol(std::uint32_t address) {
    std::ostringstream name;
    name << "nr360_guest_" << std::hex << std::setw(8) << std::setfill('0') << address;
    return name.str();
}
}

std::string emit_arm64_block(const std::vector<Instruction>& instructions,
                             std::uint32_t guest_start_address) {
    if (!instructions.empty()) {
        const auto last_offset =
            static_cast<std::uint64_t>(instructions.size() - 1u) * 4u;
        if (last_offset >
            std::uint64_t(std::numeric_limits<std::uint32_t>::max() - guest_start_address))
            throw std::invalid_argument("PowerPC block crosses the 32-bit guest address boundary");
    }

    std::unordered_map<std::uint32_t, bool> local_addresses;
    for (std::size_t index = 0; index < instructions.size(); ++index) {
        const auto address = guest_start_address + static_cast<std::uint32_t>(index * 4u);
        local_addresses.emplace(address, true);
    }

    std::ostringstream out;
    for (std::size_t index = 0; index < instructions.size(); ++index) {
        const auto pc = guest_start_address + static_cast<std::uint32_t>(index * 4u);
        const auto& instruction = instructions[index];
        const auto global_label = external_block_symbol(pc);
        out << "    .globl " << global_label << "\n"
            << global_label << ":\n"
            << block_label(pc) << ":\n";

        if (instruction.op == Op::Branch ||
            instruction.op == Op::BranchConditional) {
            const auto target = instruction.absolute
                ? instruction.branch_target
                : pc + instruction.branch_target;
            if ((target & 3u) != 0)
                throw std::invalid_argument("PowerPC branch target is not 4-byte aligned");

            const bool local_target = local_addresses.find(target) != local_addresses.end();
            const auto target_symbol = local_target
                ? block_label(target) : external_block_symbol(target);
            if (!local_target)
                out << "    .globl " << target_symbol << "\n";

            if (instruction.link) {
                out << "    ldr w9, =" << (pc + 4u) << "\n"
                    << "    str w9, [x23]\n";
            }
            if (instruction.op == Op::Branch) {
                out << "    b " << target_symbol << "\n";
                continue;
            }

            const auto skip = ".Lnr360_bc_skip_" + std::to_string(index);
            const auto bo = instruction.branch_options;
            if ((bo & 0x04u) == 0) {
                out << "    ldr w9, [x24]\n"
                    << "    sub w9, w9, #1\n"
                    << "    str w9, [x24]\n"
                    << "    cb" << ((bo & 0x02u) ? "nz" : "z")
                    << " w9, " << skip << "\n";
            }
            if ((bo & 0x10u) == 0) {
                out << "    ldr w9, [x20]\n"
                    << "    ubfx w10, w9, #" << (31u - instruction.condition_bit)
                    << ", #1\n"
                    << "    cb" << ((bo & 0x08u) ? "z" : "nz")
                    << " w10, " << skip << "\n";
            }
            out << "    b " << target_symbol << "\n"
                << skip << ":\n";
            continue;
        }
        out << emit_arm64(instruction);
    }
    return out.str();
}

} // namespace nr360
