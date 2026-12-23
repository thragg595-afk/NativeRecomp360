#include "nr360/ppc_to_arm64.hpp"

#include "nr360/arm64_encoder.hpp"
#include "nr360/ppc_decoder.hpp"

#include <cstdint>
#include <limits>
#include <stdexcept>
#include <string>
#include <unordered_map>
#include <utility>
#include <vector>

namespace nr360 {
namespace {

void emit_u32(Arm64Encoder& out, unsigned reg, std::uint32_t value) {
    out.movz_w(reg, static_cast<std::uint16_t>(value));
    out.movk_w(reg, static_cast<std::uint16_t>(value >> 16), 16);
}

void load_gpr(Arm64Encoder& out, unsigned guest_reg, unsigned host_reg) {
    if (guest_reg > 31) throw std::invalid_argument("invalid PowerPC GPR");
    out.ldr_w(host_reg, 19, guest_reg * 4);
}

void store_gpr(Arm64Encoder& out, unsigned guest_reg, unsigned host_reg) {
    if (guest_reg > 31) throw std::invalid_argument("invalid PowerPC GPR");
    out.str_w(host_reg, 19, guest_reg * 4);
}

std::uint32_t branch_destination(const Instruction& instruction,
                                 std::uint32_t guest_pc) {
    if (instruction.absolute) return instruction.branch_target;
    const auto displacement = static_cast<std::int32_t>(instruction.branch_target);
    const auto destination = static_cast<std::int64_t>(guest_pc) + displacement;
    if (destination < 0 ||
        destination > static_cast<std::int64_t>(std::numeric_limits<std::uint32_t>::max()))
        throw std::out_of_range("PowerPC branch target wraps guest address space");
    return static_cast<std::uint32_t>(destination);
}

void emit_instruction(Arm64Encoder& out, const Instruction& i,
                      std::uint32_t guest_pc,
                      std::vector<std::pair<std::size_t, std::uint32_t>>& branches) {
    switch (i.op) {
    case Op::AddImmediate:
    case Op::AddImmediateShifted: {
        if (i.ra == 0) out.movz_w(9, 0);
        else load_gpr(out, i.ra, 9);
        std::uint32_t immediate = static_cast<std::uint32_t>(
            static_cast<std::int32_t>(i.immediate));
        if (i.op == Op::AddImmediateShifted) immediate <<= 16;
        emit_u32(out, 10, immediate);
        out.add_w(11, 9, 10);
        store_gpr(out, i.rt, 11);
        return;
    }
    case Op::MultiplyImmediate:
        load_gpr(out, i.ra, 9);
        emit_u32(out, 10, static_cast<std::uint32_t>(
            static_cast<std::int32_t>(i.immediate)));
        out.mul_w(11, 9, 10);
        store_gpr(out, i.rt, 11);
        return;
    case Op::Add:
    case Op::SubtractFrom:
    case Op::MultiplyLowWord: {
        if (i.record)
            throw std::runtime_error("record-form PowerPC instruction requires CR update");
        // Arithmetic X-form: RT is the destination; RA and RB are sources.
        load_gpr(out, i.ra, 9);
        load_gpr(out, i.rb, 10);
        switch (i.op) {
        case Op::Add: out.add_w(11, 9, 10); break;
        case Op::SubtractFrom: out.sub_w(11, 10, 9); break; // rB - rA
        case Op::MultiplyLowWord: out.mul_w(11, 9, 10); break;
        default: break;
        }
        store_gpr(out, i.rt, 11);
        return;
    }
    case Op::OrRegister:
    case Op::XorRegister:
    case Op::AndRegister: {
        if (i.record)
            throw std::runtime_error("record-form PowerPC instruction requires CR update");
        // Logical X-form: RT/RS and RB are sources; RA is the destination.
        load_gpr(out, i.rt, 9);
        load_gpr(out, i.rb, 10);
        switch (i.op) {
        case Op::OrRegister: out.orr_w(11, 9, 10); break;
        case Op::XorRegister: out.eor_w(11, 9, 10); break;
        case Op::AndRegister: out.and_w(11, 9, 10); break;
        default: break;
        }
        store_gpr(out, i.ra, 11);
        return;
    }
    case Op::Negate:
        if (i.record)
            throw std::runtime_error("record-form PowerPC instruction requires CR update");
        load_gpr(out, i.ra, 9);
        out.sub_w(11, 31, 9); // WZR - source
        store_gpr(out, i.rt, 11);
        return;
    case Op::OrImmediate:
    case Op::OrImmediateShifted:
    case Op::XorImmediate:
    case Op::XorImmediateShifted: {
        load_gpr(out, i.rt, 9);
        std::uint32_t immediate = static_cast<std::uint16_t>(i.immediate);
        if (i.op == Op::OrImmediateShifted ||
            i.op == Op::XorImmediateShifted) immediate <<= 16;
        emit_u32(out, 10, immediate);
        if (i.op == Op::OrImmediate || i.op == Op::OrImmediateShifted)
            out.orr_w(11, 9, 10);
        else
            out.eor_w(11, 9, 10);
        store_gpr(out, i.ra, 11);
        return;
    }
    case Op::NorRegister:
        if (i.record)
            throw std::runtime_error("record-form PowerPC instruction requires CR update");
        load_gpr(out, i.rt, 9);
        load_gpr(out, i.rb, 10);
        out.orr_w(11, 9, 10);
        out.mvn_w(11, 11);
        store_gpr(out, i.ra, 11);
        return;
    case Op::ExtendSignHalfword:
    case Op::ExtendSignByte:
        if (i.record)
            throw std::runtime_error("record-form PowerPC instruction requires CR update");
        load_gpr(out, i.rt, 9);
        if (i.op == Op::ExtendSignHalfword) out.sxth_w(11, 9);
        else out.sxtb_w(11, 9);
        store_gpr(out, i.ra, 11);
        return;
    case Op::CountLeadingZerosWord:
        if (i.record)
            throw std::runtime_error("record-form PowerPC instruction requires CR update");
        load_gpr(out, i.rt, 9);
        out.clz_w(11, 9);
        store_gpr(out, i.ra, 11);
        return;
    case Op::Branch: {
        if (i.link)
            throw std::runtime_error("linked PowerPC branch is not supported by this backend");
        const auto target = branch_destination(i, guest_pc);
        const auto native_index = out.words().size();
        out.b(0);
        branches.emplace_back(native_index, target);
        return;
    }
    default:
        throw std::runtime_error("PowerPC operation is not machine-code translated: " +
                                 describe(i));
    }
}

} // namespace

std::vector<std::uint8_t> PpcToArm64::compile_block(
    const std::vector<std::uint32_t>& ppc_words,
    std::uint32_t guest_start_address) const {
    if ((guest_start_address & 3u) != 0)
        throw std::invalid_argument("guest block address must be 4-byte aligned");
    if (ppc_words.size() >
        (static_cast<std::uint64_t>(std::numeric_limits<std::uint32_t>::max()) -
         guest_start_address) / 4u + 1u)
        throw std::out_of_range("PowerPC block exceeds guest address space");

    Arm64Encoder out;
    std::unordered_map<std::uint32_t, std::size_t> guest_to_native;
    std::vector<std::pair<std::size_t, std::uint32_t>> branches;
    guest_to_native.reserve(ppc_words.size());

    for (std::size_t index = 0; index < ppc_words.size(); ++index) {
        const auto guest_pc = static_cast<std::uint32_t>(
            static_cast<std::uint64_t>(guest_start_address) + index * 4u);
        guest_to_native.emplace(guest_pc, out.words().size());
        const auto decoded = decode_ppc(ppc_words[index]);
        emit_instruction(out, decoded, guest_pc, branches);
    }

    for (const auto& [branch_index, guest_target] : branches) {
        const auto target = guest_to_native.find(guest_target);
        if (target == guest_to_native.end())
            throw std::runtime_error("PowerPC branch target is outside the compiled block");
        const auto byte_delta =
            (static_cast<std::int64_t>(target->second) -
             static_cast<std::int64_t>(branch_index)) * 4;
        if (byte_delta < std::numeric_limits<std::int32_t>::min() ||
            byte_delta > std::numeric_limits<std::int32_t>::max())
            throw std::out_of_range("AArch64 branch relocation exceeds 32-bit delta");
        out.patch_b(branch_index, static_cast<std::int32_t>(byte_delta));
    }

    return out.bytes();
}

} // namespace nr360
