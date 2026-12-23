#include "nr360/ppc_to_arm64.hpp"

#include "nr360/arm64_encoder.hpp"
#include "nr360/cpu.hpp"
#include "nr360/ppc_decoder.hpp"
#include "nr360/jit_memory_helpers.hpp"

#include <cstddef>
#include <cstdint>
#include <exception>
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

void load_cpu_field(Arm64Encoder& out, std::size_t offset, unsigned host_reg) {
    if ((offset & 3u) != 0 || offset > 16380u)
        throw std::logic_error("CpuState field offset is not encodable");
    out.ldr_w(host_reg, 20, static_cast<unsigned>(offset));
}

void store_cpu_field(Arm64Encoder& out, std::size_t offset, unsigned host_reg) {
    if ((offset & 3u) != 0 || offset > 16380u)
        throw std::logic_error("CpuState field offset is not encodable");
    out.str_w(host_reg, 20, static_cast<unsigned>(offset));
}

void write_xer_overflow_from_flag(Arm64Encoder& out, unsigned overflow_reg) {
    // Replace OV, keep SO sticky, and preserve CA/reserved XER bits.
    load_cpu_field(out, offsetof(CpuState, xer), 13);
    emit_u32(out, 14, ~(1u << 30));
    out.and_w(13, 13, 14);
    emit_u32(out, 14, 30);
    out.lslv_w(overflow_reg, overflow_reg, 14);
    out.orr_w(13, 13, overflow_reg);
    emit_u32(out, 14, 31);
    out.lsrv_w(12, 13, 14);
    emit_u32(out, 14, 1);
    out.and_w(12, 12, 14);
    emit_u32(out, 14, 30);
    out.lsrv_w(14, 13, 14);
    emit_u32(out, 15, 1);
    out.and_w(14, 14, 15);
    out.orr_w(12, 12, 14);
    emit_u32(out, 14, 31);
    out.lslv_w(12, 12, 14);
    emit_u32(out, 14, ~(1u << 31));
    out.and_w(13, 13, 14);
    out.orr_w(13, 13, 12);
    store_cpu_field(out, offsetof(CpuState, xer), 13);
}

void write_cr_field_from_flags(Arm64Encoder& out, unsigned cr_field,
                               int lt_condition, unsigned gt_condition,
                               unsigned eq_condition) {
    if (cr_field > 7) throw std::invalid_argument("invalid PowerPC CR field");
    if (lt_condition < 0) out.movz_w(9, 0);
    else {
        out.cset_w(9, static_cast<unsigned>(lt_condition));
        out.movz_w(14, 8);
        out.mul_w(9, 9, 14);
    }
    out.cset_w(10, gt_condition);
    out.movz_w(14, 4);
    out.mul_w(10, 10, 14);
    out.orr_w(11, 9, 10);
    out.cset_w(10, eq_condition);
    out.movz_w(14, 2);
    out.mul_w(10, 10, 14);
    out.orr_w(11, 11, 10);

    // Copy XER[SO] into the low bit of the CR field.
    load_cpu_field(out, offsetof(CpuState, xer), 10);
    out.movz_w(14, 31);
    out.lsrv_w(10, 10, 14);
    out.movz_w(14, 1);
    out.and_w(10, 10, 14);
    out.orr_w(11, 11, 10);

    const unsigned shift = (7u - cr_field) * 4u;
    out.movz_w(14, static_cast<std::uint16_t>(shift));
    out.lslv_w(11, 11, 14);
    const std::uint32_t keep_mask = ~(0x0fu << shift);
    emit_u32(out, 13, keep_mask);
    load_cpu_field(out, offsetof(CpuState, cr), 12);
    out.and_w(12, 12, 13);
    out.orr_w(12, 12, 11);
    store_cpu_field(out, offsetof(CpuState, cr), 12);
}

std::uint32_t branch_destination(const Instruction& instruction,
                                 std::uint32_t guest_pc) {
    if (instruction.absolute) return instruction.branch_target;
    // PowerPC is a 32-bit architecture: relative effective-address
    // calculation wraps modulo 2^32 rather than trapping at the address-space
    // boundary.
    return guest_pc + instruction.branch_target;
}

std::uint32_t ppc_mask(unsigned begin, unsigned end) {
    std::uint32_t mask = 0;
    for (unsigned bit = 0; bit < 32; ++bit) {
        const bool included = begin <= end ? (bit >= begin && bit <= end)
                                           : (bit >= begin || bit <= end);
        if (included) mask |= (1u << (31u - bit));
    }
    return mask;
}


void emit_u64(Arm64Encoder& out, unsigned reg, std::uint64_t value) {
    out.movz_x(reg, static_cast<std::uint16_t>(value));
    out.movk_x(reg, static_cast<std::uint16_t>(value >> 16), 16);
    out.movk_x(reg, static_cast<std::uint16_t>(value >> 32), 32);
    out.movk_x(reg, static_cast<std::uint16_t>(value >> 48), 48);
}

void emit_memory_instruction(Arm64Encoder& out, const Instruction& i,
                             std::uint32_t guest_pc,
                             std::vector<std::size_t>& memory_fault_exits) {
    const bool indexed =
        i.op == Op::LoadByteZeroIndexed ||
        i.op == Op::LoadHalfwordZeroIndexed ||
        i.op == Op::LoadHalfwordAlgebraicIndexed ||
        i.op == Op::LoadWordZeroIndexed ||
        i.op == Op::StoreByteIndexed ||
        i.op == Op::StoreHalfwordIndexed ||
        i.op == Op::StoreWordIndexed;
    const bool store =
        i.op == Op::StoreByte || i.op == Op::StoreHalfword ||
        i.op == Op::StoreWord || i.op == Op::StoreByteIndexed ||
        i.op == Op::StoreHalfwordIndexed || i.op == Op::StoreWordIndexed;

    std::uint32_t operation = 0;
    switch (i.op) {
    case Op::LoadByteZero: case Op::LoadByteZeroIndexed:
        operation = static_cast<std::uint32_t>(JitMemoryOperation::LoadByteZero); break;
    case Op::LoadHalfwordZero: case Op::LoadHalfwordZeroIndexed:
        operation = static_cast<std::uint32_t>(JitMemoryOperation::LoadHalfwordZero); break;
    case Op::LoadHalfwordAlgebraic: case Op::LoadHalfwordAlgebraicIndexed:
        operation = static_cast<std::uint32_t>(JitMemoryOperation::LoadHalfwordAlgebraic); break;
    case Op::LoadWordZero: case Op::LoadWordZeroIndexed:
        operation = static_cast<std::uint32_t>(JitMemoryOperation::LoadWordZero); break;
    case Op::StoreByte: case Op::StoreByteIndexed:
        operation = static_cast<std::uint32_t>(JitMemoryOperation::StoreByte); break;
    case Op::StoreHalfword: case Op::StoreHalfwordIndexed:
        operation = static_cast<std::uint32_t>(JitMemoryOperation::StoreHalfword); break;
    case Op::StoreWord: case Op::StoreWordIndexed:
        operation = static_cast<std::uint32_t>(JitMemoryOperation::StoreWord); break;
    default:
        throw std::logic_error("non-memory operation passed to JIT memory emitter");
    }

    if (i.ra == 0) out.movz_w(9, 0);
    else load_gpr(out, i.ra, 9);
    if (indexed) {
        load_gpr(out, i.rb, 10);
        out.add_w(11, 9, 10);
    } else {
        emit_u32(out, 10, static_cast<std::uint32_t>(
            static_cast<std::int32_t>(i.immediate)));
        out.add_w(11, 9, 10);
    }

    // Preserve the faulting guest PC. The helper reports failure through its
    // return value; the wrapper rethrows the captured C++ exception later.
    emit_u32(out, 12, guest_pc);
    store_cpu_field(out, offsetof(CpuState, pc), 12);

    if (store) load_gpr(out, i.rt, 13);
    else out.movz_w(13, 0);
    out.mov_x(0, 21); // GuestMemory*
    out.mov_x(1, 20); // CpuState*
    out.orr_w(2, 11, 11); // effective address
    out.orr_w(3, 13, 13); // store value (ignored for loads)
    out.movz_w(4, static_cast<std::uint16_t>(operation));
    out.movz_w(5, i.rt);
    const auto helper_address = reinterpret_cast<std::uintptr_t>(&jit_memory_access);
    emit_u64(out, 16, static_cast<std::uint64_t>(helper_address));
    out.blr_x(16);
    out.cmp_w(0, 31);
    memory_fault_exits.push_back(out.words().size());
    out.b_cond(0, 1); // nonzero status exits the block without advancing PC
}

void emit_instruction(Arm64Encoder& out, const Instruction& i,
                      std::uint32_t guest_pc,
                      std::vector<std::pair<std::size_t, std::uint32_t>>& branches,
                      std::vector<std::size_t>& block_exits,
                      std::vector<std::size_t>& memory_fault_exits) {
    switch (i.op) {
    case Op::LoadByteZero:
    case Op::LoadHalfwordZero:
    case Op::LoadHalfwordAlgebraic:
    case Op::LoadWordZero:
    case Op::StoreByte:
    case Op::StoreHalfword:
    case Op::StoreWord:
    case Op::LoadByteZeroIndexed:
    case Op::LoadHalfwordZeroIndexed:
    case Op::LoadHalfwordAlgebraicIndexed:
    case Op::LoadWordZeroIndexed:
    case Op::StoreByteIndexed:
    case Op::StoreHalfwordIndexed:
    case Op::StoreWordIndexed:
        emit_memory_instruction(out, i, guest_pc, memory_fault_exits);
        return;
    case Op::CompareImmediate:
    case Op::CompareLogicalImmediate:
    case Op::CompareRegister:
    case Op::CompareLogicalRegister: {
        if (i.op == Op::CompareImmediate || i.op == Op::CompareLogicalImmediate) {
            load_gpr(out, i.ra, 9);
            const std::uint32_t immediate =
                i.op == Op::CompareImmediate
                    ? static_cast<std::uint32_t>(static_cast<std::int32_t>(i.immediate))
                    : static_cast<std::uint16_t>(i.immediate);
            emit_u32(out, 10, immediate);
        } else {
            load_gpr(out, i.ra, 9);
            load_gpr(out, i.rb, 10);
        }
        out.cmp_w(9, 10);
        const bool logical = i.op == Op::CompareLogicalImmediate ||
                             i.op == Op::CompareLogicalRegister;
        write_cr_field_from_flags(out, i.crfd,
                                  logical ? 3 : 11,
                                  logical ? 8 : 12,
                                  0);
        return;
    }
    case Op::AndImmediate:
    case Op::AndImmediateShifted: {
        load_gpr(out, i.rt, 9);
        std::uint32_t immediate = static_cast<std::uint16_t>(i.immediate);
        if (i.op == Op::AndImmediateShifted) immediate <<= 16;
        emit_u32(out, 10, immediate);
        out.and_w(11, 9, 10);
        store_gpr(out, i.ra, 11);
        out.cmp_w(11, 31);
        // andi. / andis. are logical record forms and always update CR0.
        write_cr_field_from_flags(out, 0, 11, 12, 0);
        return;
    }
    case Op::AddImmediateCarry:
    case Op::AddImmediateCarryRecord:
    case Op::SubtractFromImmediateCarry: {
        load_gpr(out, i.ra, 9);
        const auto immediate = static_cast<std::uint32_t>(
            static_cast<std::int32_t>(i.immediate));
        emit_u32(out, 10, immediate);
        if (i.op == Op::SubtractFromImmediateCarry) {
            // subfic computes SI - RA; CA is set when the unsigned
            // subtraction does not borrow.
            out.sub_w(11, 10, 9);
            out.cmp_w(10, 9);
            out.cset_w(12, 2); // HS: SI >= RA
        } else {
            // addic computes RA + SI; unsigned carry is result < RA.
            out.add_w(11, 9, 10);
            out.cmp_w(11, 9);
            out.cset_w(12, 3); // LO: result < RA
        }
        store_gpr(out, i.rt, 11);
        // XER[CA] is bit 29. Preserve every other XER bit.
        load_cpu_field(out, offsetof(CpuState, xer), 13);
        emit_u32(out, 14, ~(1u << 29));
        out.and_w(13, 13, 14);
        emit_u32(out, 14, 29);
        out.lslv_w(12, 12, 14);
        out.orr_w(13, 13, 12);
        store_cpu_field(out, offsetof(CpuState, xer), 13);
        if (i.op == Op::AddImmediateCarryRecord) {
            out.cmp_w(11, 31);
            write_cr_field_from_flags(out, 0, 11, 12, 0);
        }
        return;
    }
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
    case Op::RotateLeftWordImmediateMask:
    case Op::RotateLeftWordImmediateInsert:
    case Op::RotateLeftWordRegisterMask: {
        load_gpr(out, i.rt, 9);
        // PPC rotate-left is ARM64 ROR by (32 - SH) modulo 32.
        if (i.op == Op::RotateLeftWordRegisterMask) {
            load_gpr(out, i.rb, 10);
            out.sub_w(12, 31, 10); // negate shift; low five bits implement PPC rotate-left
            out.rorv_w(10, 9, 12);
        } else {
            const unsigned ror_amount = (32u - i.shift) & 31u;
            out.extr_w(10, 9, 9, ror_amount);
        }
        const std::uint32_t mask = ppc_mask(i.mask_begin, i.mask_end);
        emit_u32(out, 12, mask);
        out.and_w(11, 10, 12);
        if (i.op == Op::RotateLeftWordImmediateInsert) {
            load_gpr(out, i.ra, 9);
            emit_u32(out, 12, ~mask);
            out.and_w(9, 9, 12);
            out.orr_w(11, 9, 11);
        }
        store_gpr(out, i.ra, 11);
        if (i.record) {
            out.cmp_w(11, 31);
            write_cr_field_from_flags(out, 0, 11, 12, 0);
        }
        return;
    }
    case Op::MultiplyImmediate:
        load_gpr(out, i.ra, 9);
        emit_u32(out, 10, static_cast<std::uint32_t>(
            static_cast<std::int32_t>(i.immediate)));
        out.mul_w(11, 9, 10);
        store_gpr(out, i.rt, 11);
        return;
    case Op::AddCarry:
    case Op::AddExtended:
    case Op::SubtractFromCarry:
    case Op::SubtractFromExtended: {
        load_gpr(out, i.ra, 9);
        load_gpr(out, i.rb, 10);
        // Preserve the second source when carry-in lowering reuses its
        // temporary register for the final result.
        if (i.overflow && i.op == Op::AddExtended) out.orr_w(15, 10, 10);
        if (i.overflow && i.op == Op::SubtractFromExtended) out.orr_w(15, 9, 9);
        if (i.op == Op::AddCarry || i.op == Op::AddExtended) {
            if (i.op == Op::AddExtended) {
                load_cpu_field(out, offsetof(CpuState, xer), 13);
                emit_u32(out, 14, 29);
                out.lsrv_w(14, 13, 14);
                emit_u32(out, 13, 1);
                out.and_w(14, 14, 13); // carry-in
            } else {
                emit_u32(out, 14, 0);
            }
            out.add_w(11, 9, 10);       // partial sum
            out.cmp_w(11, 9);
            out.cset_w(12, 3);          // carry from RA + RB
            if (i.op == Op::AddExtended) {
                out.add_w(10, 11, 14);  // add carry-in
                out.cmp_w(10, 11);
                out.cset_w(13, 3);      // carry from adding carry-in
                out.orr_w(12, 12, 13);
                store_gpr(out, i.rt, 10);
            } else {
                store_gpr(out, i.rt, 11);
            }
        } else {
            // PowerPC subtract-from computes RB - RA.
            out.sub_w(11, 10, 9);
            out.cmp_w(10, 9);
            if (i.op == Op::SubtractFromCarry) {
                out.cset_w(12, 2); // HS: RB >= RA (no borrow)
            } else {
                // subfe computes RB - RA - 1 + CA_in. CA_out is
                // RB > RA when CA_in=0, and RB >= RA when CA_in=1.
                out.cset_w(12, 8); // HI: RB > RA
                out.cset_w(13, 2); // HS: RB >= RA
                load_cpu_field(out, offsetof(CpuState, xer), 14);
                emit_u32(out, 9, 29);
                out.lsrv_w(14, 14, 9);
                emit_u32(out, 9, 1);
                out.and_w(14, 14, 9);
                out.cmp_w(14, 31);
                out.csel_w(12, 13, 12, 1); // NE selects HS when CA_in=1
                // result = (RB - RA) - 1 + CA_in
                emit_u32(out, 9, 1);
                out.sub_w(11, 11, 9);
                out.add_w(11, 11, 14);
            }
            store_gpr(out, i.rt, 11);
        }

        // Update only XER[CA], leaving OV, SO and reserved bits untouched.
        load_cpu_field(out, offsetof(CpuState, xer), 13);
        emit_u32(out, 14, ~(1u << 29));
        out.and_w(13, 13, 14);
        emit_u32(out, 14, 29);
        out.lslv_w(12, 12, 14);
        out.orr_w(13, 13, 12);
        store_cpu_field(out, offsetof(CpuState, xer), 13);

        if (i.overflow) {
            // addco and subfco use the signed-overflow bit of their
            // 32-bit arithmetic result; CA has already been committed.
            if (i.op == Op::AddCarry || i.op == Op::AddExtended) {
                const unsigned rhs = i.op == Op::AddExtended ? 15u : 10u;
                const unsigned result = i.op == Op::AddExtended ? 10u : 11u;
                out.eor_w(12, 9, rhs);
                out.mvn_w(12, 12);
                out.eor_w(14, 9, result);
                out.and_w(12, 12, 14);
            } else if (i.op == Op::SubtractFromExtended) {
                // subfe is RB + ~RA + CA; this is the signed-overflow
                // predicate for the effective two's-complement addition.
                out.eor_w(12, 10, 15);
                out.eor_w(14, 10, 11);
                out.and_w(12, 12, 14);
            } else {
                out.eor_w(12, 10, 9);
                out.eor_w(14, 10, 11);
                out.and_w(12, 12, 14);
            }
            emit_u32(out, 14, 31);
            out.lsrv_w(12, 12, 14);
            write_xer_overflow_from_flag(out, 12);
        }

        if (i.record) {
            if (i.op == Op::AddExtended) out.cmp_w(10, 31);
            else out.cmp_w(11, 31);
            write_cr_field_from_flags(out, 0, 11, 12, 0);
        }
        return;
    }
    case Op::AddZeroExtended:
    case Op::AddMinusOneExtended: {
        load_gpr(out, i.ra, 9);
        // Both instructions consume XER[CA], stored at bit 29.
        load_cpu_field(out, offsetof(CpuState, xer), 13);
        emit_u32(out, 14, 29);
        out.lsrv_w(10, 13, 14);
        emit_u32(out, 14, 1);
        out.and_w(10, 10, 14);

        if (i.op == Op::AddZeroExtended) {
            // addze: RA + CA; carry-out is detected by unsigned wraparound.
            out.add_w(11, 9, 10);
            out.cmp_w(11, 9);
            out.cset_w(12, 3); // LO: result < RA
        } else {
            // addme: RA - 1 + CA; carry-out iff CA_in is set or RA != 0.
            emit_u32(out, 14, 1);
            out.sub_w(11, 9, 14);
            out.add_w(11, 11, 10);
            out.cmp_w(9, 31);
            out.cset_w(12, 1); // NE: RA != 0
            out.orr_w(12, 12, 10);
        }

        store_gpr(out, i.rt, 11);
        // Replace only XER[CA], preserving SO, OV and all other XER bits.
        load_cpu_field(out, offsetof(CpuState, xer), 13);
        emit_u32(out, 14, ~(1u << 29));
        out.and_w(13, 13, 14);
        emit_u32(out, 14, 29);
        out.lslv_w(12, 12, 14);
        out.orr_w(13, 13, 12);
        store_cpu_field(out, offsetof(CpuState, xer), 13);

        if (i.overflow) {
            // Signed overflow is possible only at the endpoint adjacent to
            // the signed range, depending on the incoming carry.
            if (i.op == Op::AddZeroExtended) {
                emit_u32(out, 14, 0x7fffffffu);
                out.cmp_w(9, 14);
                out.cset_w(12, 0); // RA == INT32_MAX
                out.and_w(12, 12, 10); // and CA_in
            } else {
                emit_u32(out, 14, 0x80000000u);
                out.cmp_w(9, 14);
                out.cset_w(12, 0); // RA == INT32_MIN
                emit_u32(out, 14, 1);
                out.eor_w(14, 10, 14); // !CA_in
                out.and_w(12, 12, 14);
            }
            write_xer_overflow_from_flag(out, 12);
        }

        if (i.record) {
            out.cmp_w(11, 31);
            write_cr_field_from_flags(out, 0, 11, 12, 0);
        }
        return;
    }
    case Op::Add: {
        load_gpr(out, i.ra, 9);
        load_gpr(out, i.rb, 10);
        out.add_w(11, 9, 10);
        store_gpr(out, i.rt, 11);
        if (i.overflow) {
            // Signed overflow: ~(RA ^ RB) & (RA ^ result), sign bit.
            out.eor_w(12, 9, 10);
            out.mvn_w(12, 12);
            out.eor_w(14, 9, 11);
            out.and_w(12, 12, 14);
            emit_u32(out, 14, 31);
            out.lsrv_w(12, 12, 14);

            load_cpu_field(out, offsetof(CpuState, xer), 13);
            emit_u32(out, 14, ~(1u << 30));
            out.and_w(13, 13, 14);
            emit_u32(out, 14, 30);
            out.lslv_w(12, 12, 14);
            out.orr_w(13, 13, 12);
            // SO = old SO | new OV; preserve its sticky behavior.
            emit_u32(out, 14, 31);
            out.lsrv_w(12, 13, 14);
            emit_u32(out, 14, 1);
            out.and_w(12, 12, 14);
            // OV is already in bit 30; fold it into SO.
            emit_u32(out, 14, 30);
            out.lsrv_w(14, 13, 14);
            emit_u32(out, 15, 1);
            out.and_w(14, 14, 15);
            out.orr_w(12, 12, 14);
            emit_u32(out, 14, 31);
            out.lslv_w(12, 12, 14);
            emit_u32(out, 14, ~(1u << 31));
            out.and_w(13, 13, 14);
            out.orr_w(13, 13, 12);
            store_cpu_field(out, offsetof(CpuState, xer), 13);
        }
        if (i.record) {
            out.cmp_w(11, 31);
            write_cr_field_from_flags(out, 0, 11, 12, 0);
        }
        return;
    }
    case Op::SubtractFrom:
    case Op::MultiplyLowWord: {
        load_gpr(out, i.ra, 9);
        load_gpr(out, i.rb, 10);
        if (i.op == Op::SubtractFrom) {
            out.sub_w(11, 10, 9);
            store_gpr(out, i.rt, 11);
            if (i.overflow) {
                // Signed overflow for RB - RA: (RB ^ RA) & (RB ^ result).
                out.eor_w(12, 10, 9);
                out.eor_w(14, 10, 11);
                out.and_w(12, 12, 14);
                emit_u32(out, 14, 31);
                out.lsrv_w(12, 12, 14);
                write_xer_overflow_from_flag(out, 12);
            }
        } else if (i.overflow) {
            // mullwo computes a signed 64-bit product. Overflow is present
            // exactly when the full product differs from sign-extending its
            // low 32-bit result.
            out.smull_x(11, 9, 10);
            out.sxtw_x(12, 11);
            out.cmp_x(11, 12);
            out.cset_w(13, 1); // NE: discarded high bits are not sign extension
            store_gpr(out, i.rt, 11);
            write_xer_overflow_from_flag(out, 13);
        } else {
            out.mul_w(11, 9, 10);
            store_gpr(out, i.rt, 11);
        }
        if (i.record) {
            out.cmp_w(11, 31);
            write_cr_field_from_flags(out, 0, 11, 12, 0);
        }
        return;
    }
    case Op::ShiftLeftWord:
    case Op::ShiftRightWord: {
        // PPC X-form shifts use RS as the source, RA as the destination,
        // and the low six bits of RB as the shift count.
        load_gpr(out, i.rt, 9);
        load_gpr(out, i.rb, 10);
        if (i.op == Op::ShiftLeftWord) out.lslv_w(11, 9, 10);
        else out.lsrv_w(11, 9, 10);
        // AArch64 variable shifts use only five count bits. PPC returns zero
        // for counts 32..63, so select WZR when count bit 5 is set.
        emit_u32(out, 13, 32u);
        out.and_w(12, 10, 13);
        out.cmp_w(12, 31);
        out.csel_w(11, 11, 31, 0); // EQ: shifted value if bit 5 is clear, else zero
        store_gpr(out, i.ra, 11);
        if (i.record) {
            out.cmp_w(11, 31);
            write_cr_field_from_flags(out, 0, 11, 12, 0);
        }
        return;
    }
    case Op::OrRegister:
    case Op::XorRegister:
    case Op::AndRegister:
    case Op::EquivalenceRegister:
    case Op::NandRegister:
    case Op::AndComplementRegister:
    case Op::OrComplementRegister: {
        // Logical X-form: RT/RS and RB are sources; RA is the destination.
        load_gpr(out, i.rt, 9);
        load_gpr(out, i.rb, 10);
        switch (i.op) {
        case Op::OrRegister: out.orr_w(11, 9, 10); break;
        case Op::XorRegister: out.eor_w(11, 9, 10); break;
        case Op::AndRegister: out.and_w(11, 9, 10); break;
        case Op::EquivalenceRegister: out.eor_w(11, 9, 10); out.mvn_w(11, 11); break;
        case Op::NandRegister: out.and_w(11, 9, 10); out.mvn_w(11, 11); break;
        case Op::AndComplementRegister: out.mvn_w(10, 10); out.and_w(11, 9, 10); break;
        case Op::OrComplementRegister: out.mvn_w(10, 10); out.orr_w(11, 9, 10); break;
        default: break;
        }
        store_gpr(out, i.ra, 11);
        if (i.record) {
            out.cmp_w(11, 31);
            write_cr_field_from_flags(out, 0, 11, 12, 0);
        }
        return;
    }
    case Op::Negate:
        load_gpr(out, i.ra, 9);
        out.sub_w(11, 31, 9); // WZR - source
        store_gpr(out, i.rt, 11);
        if (i.overflow) {
            emit_u32(out, 14, 0x80000000u);
            out.cmp_w(9, 14);
            out.cset_w(12, 0); // EQ: negating INT32_MIN overflows.
            write_xer_overflow_from_flag(out, 12);
        }
        if (i.record) {
            out.cmp_w(11, 31);
            write_cr_field_from_flags(out, 0, 11, 12, 0);
        }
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
        load_gpr(out, i.rt, 9);
        load_gpr(out, i.rb, 10);
        out.orr_w(11, 9, 10);
        out.mvn_w(11, 11);
        store_gpr(out, i.ra, 11);
        if (i.record) {
            out.cmp_w(11, 31);
            write_cr_field_from_flags(out, 0, 11, 12, 0);
        }
        return;
    case Op::ExtendSignHalfword:
    case Op::ExtendSignByte:
        load_gpr(out, i.rt, 9);
        if (i.op == Op::ExtendSignHalfword) out.sxth_w(11, 9);
        else out.sxtb_w(11, 9);
        store_gpr(out, i.ra, 11);
        if (i.record) {
            out.cmp_w(11, 31);
            write_cr_field_from_flags(out, 0, 11, 12, 0);
        }
        return;
    case Op::CountLeadingZerosWord:
        load_gpr(out, i.rt, 9);
        out.clz_w(11, 9);
        store_gpr(out, i.ra, 11);
        if (i.record) {
            out.cmp_w(11, 31);
            write_cr_field_from_flags(out, 0, 11, 12, 0);
        }
        return;
    case Op::MoveFromConditionRegister:
        load_cpu_field(out, offsetof(CpuState, cr), 9);
        store_gpr(out, i.rt, 9);
        return;
    case Op::MoveToConditionRegister: {
        if (i.cr_mask == 0) return;
        load_gpr(out, i.rt, 9);
        load_cpu_field(out, offsetof(CpuState, cr), 10);
        // FXM bit 7 selects CR0, down to bit 0 selecting CR7.
        for (unsigned field = 0; field < 8; ++field) {
            if ((i.cr_mask & (1u << (7u - field))) == 0) continue;
            const unsigned shift = (7u - field) * 4u;
            const std::uint32_t field_mask = 0x0fu << shift;
            emit_u32(out, 11, ~field_mask);
            out.and_w(10, 10, 11);
            emit_u32(out, 12, shift);
            out.lsrv_w(13, 9, 12);
            out.movz_w(14, 0x0f);
            out.and_w(13, 13, 14);
            out.lslv_w(13, 13, 12);
            out.orr_w(10, 10, 13);
        }
        store_cpu_field(out, offsetof(CpuState, cr), 10);
        return;
    }
    case Op::MoveFromLinkRegister:
        load_cpu_field(out, offsetof(CpuState, lr), 9);
        store_gpr(out, i.rt, 9);
        return;
    case Op::MoveToLinkRegister:
        load_gpr(out, i.rt, 9);
        store_cpu_field(out, offsetof(CpuState, lr), 9);
        return;
    case Op::MoveFromCountRegister:
        load_cpu_field(out, offsetof(CpuState, ctr), 9);
        store_gpr(out, i.rt, 9);
        return;
    case Op::MoveToCountRegister:
        load_gpr(out, i.rt, 9);
        store_cpu_field(out, offsetof(CpuState, ctr), 9);
        return;
    case Op::BranchConditional: {
        if (i.link) {
            emit_u32(out, 9, guest_pc + 4u);
            store_cpu_field(out, offsetof(CpuState, lr), 9);
        }
        std::vector<std::pair<std::size_t, unsigned>> failures;
        const unsigned bo = i.branch_options;
        if ((bo & 0x04u) == 0) {
            load_cpu_field(out, offsetof(CpuState, ctr), 9);
            out.movz_w(10, 1);
            out.sub_w(9, 9, 10);
            store_cpu_field(out, offsetof(CpuState, ctr), 9);
            out.movz_w(10, 0);
            out.cmp_w(9, 10);
            // CTR_ok = (CTR != 0) XOR BO[3].
            failures.emplace_back(out.words().size(), (bo & 0x02u) != 0 ? 1u : 0u);
            out.b_cond(0, (bo & 0x02u) != 0 ? 1u : 0u);
        }
        if ((bo & 0x10u) == 0) {
            load_cpu_field(out, offsetof(CpuState, cr), 9);
            out.movz_w(10, 31u - i.condition_bit);
            out.lsrv_w(9, 9, 10);
            out.movz_w(10, 1);
            out.and_w(9, 9, 10);
            out.movz_w(10, 0);
            out.cmp_w(9, 10);
            // The selected CR bit must equal BO[1].
            failures.emplace_back(out.words().size(), (bo & 0x08u) != 0 ? 0u : 1u);
            out.b_cond(0, (bo & 0x08u) != 0 ? 0u : 1u);
        }
        const auto target = branch_destination(i, guest_pc);
        const auto native_index = out.words().size();
        out.b(0);
        branches.emplace_back(native_index, target);
        const auto fallthrough = out.words().size();
        for (const auto& failure : failures) {
            const auto delta = static_cast<std::int64_t>(fallthrough) -
                               static_cast<std::int64_t>(failure.first);
            out.patch_b_cond(failure.first, static_cast<std::int32_t>(delta * 4));
        }
        return;
    }
    case Op::Branch: {
        if (i.link) {
            emit_u32(out, 9, guest_pc + 4u);
            store_cpu_field(out, offsetof(CpuState, lr), 9);
        }
        const auto target = branch_destination(i, guest_pc);
        const auto native_index = out.words().size();
        out.b(0);
        branches.emplace_back(native_index, target);
        return;
    }
    case Op::BranchConditionalToLinkRegister:
    case Op::BranchConditionalToCountRegister: {
        const bool to_ctr = i.op == Op::BranchConditionalToCountRegister;
        const unsigned bo = i.branch_options;
        if (to_ctr && (bo & 0x04u) == 0)
            throw std::runtime_error("bcctr requires BO[2] = 1");

        // Capture the destination before LK can overwrite LR (bclrl).
        load_cpu_field(out, to_ctr ? offsetof(CpuState, ctr)
                                   : offsetof(CpuState, lr), 9);
        emit_u32(out, 10, 0xfffffffcu);
        out.and_w(9, 9, 10);

        std::vector<std::pair<std::size_t, unsigned>> failures;
        if (!to_ctr && (bo & 0x04u) == 0) {
            load_cpu_field(out, offsetof(CpuState, ctr), 11);
            out.movz_w(10, 1);
            out.sub_w(11, 11, 10);
            store_cpu_field(out, offsetof(CpuState, ctr), 11);
            out.movz_w(10, 0);
            out.cmp_w(11, 10);
            // CTR_ok = (CTR != 0) XOR BO[3].
            failures.emplace_back(out.words().size(),
                                  (bo & 0x02u) != 0 ? 1u : 0u);
            out.b_cond(0, (bo & 0x02u) != 0 ? 1u : 0u);
        }
        if ((bo & 0x10u) == 0) {
            load_cpu_field(out, offsetof(CpuState, cr), 11);
            out.movz_w(10, 31u - i.condition_bit);
            out.lsrv_w(11, 11, 10);
            out.movz_w(10, 1);
            out.and_w(11, 11, 10);
            out.movz_w(10, 0);
            out.cmp_w(11, 10);
            // The selected CR bit must equal BO[1].
            failures.emplace_back(out.words().size(),
                                  (bo & 0x08u) != 0 ? 0u : 1u);
            out.b_cond(0, (bo & 0x08u) != 0 ? 0u : 1u);
        }

        if (i.link) {
            emit_u32(out, 11, guest_pc + 4u);
            store_cpu_field(out, offsetof(CpuState, lr), 11);
        }
        store_cpu_field(out, offsetof(CpuState, pc), 9);
        const auto exit_branch = out.words().size();
        out.b(0);
        block_exits.push_back(exit_branch);

        const auto fallthrough = out.words().size();
        for (const auto& failure : failures) {
            const auto delta = static_cast<std::int64_t>(fallthrough) -
                               static_cast<std::int64_t>(failure.first);
            out.patch_b_cond(failure.first, static_cast<std::int32_t>(delta * 4));
        }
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
    std::uint32_t guest_start_address,
    bool force_branch_exit) const {
    if ((guest_start_address & 3u) != 0)
        throw std::invalid_argument("guest block address must be 4-byte aligned");
    // A 32-bit PPC instruction address wraps at 0xffffffff. A block
    // cannot contain more than 2^30 distinct aligned instruction addresses.
    if (ppc_words.size() > (std::uint64_t{1} << 30))
        throw std::length_error("PowerPC block contains more than the address space");

    Arm64Encoder out;
    std::unordered_map<std::uint32_t, std::size_t> guest_to_native;
    std::vector<std::pair<std::size_t, std::uint32_t>> branches;
    std::vector<std::size_t> block_exits;
    std::vector<std::size_t> memory_fault_exits;
    std::vector<std::pair<std::size_t, std::uint32_t>> dispatcher_branch_exits;
    guest_to_native.reserve(ppc_words.size());

    for (std::size_t index = 0; index < ppc_words.size(); ++index) {
        const auto guest_pc = static_cast<std::uint32_t>(
            static_cast<std::uint64_t>(guest_start_address) + index * 4u);
        if (!guest_to_native.emplace(guest_pc, out.words().size()).second)
            throw std::invalid_argument("PowerPC block contains duplicate wrapped guest addresses");
        const auto decoded = decode_ppc(ppc_words[index]);
        emit_instruction(out, decoded, guest_pc, branches, block_exits, memory_fault_exits);
    }

    for (const auto& [branch_index, guest_target] : branches) {
        if (force_branch_exit) {
            dispatcher_branch_exits.emplace_back(branch_index, guest_target);
            continue;
        }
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

    // A normal fallthrough (including a conditional branch not taken) must
    // expose the next guest instruction to the dispatcher. Indirect exits
    // branch past this store after writing their own destination to CpuState::pc.
    const auto fallthrough_pc = static_cast<std::uint32_t>(
        static_cast<std::uint64_t>(guest_start_address) +
        static_cast<std::uint64_t>(ppc_words.size()) * 4u);
    emit_u32(out, 9, fallthrough_pc);
    store_cpu_field(out, offsetof(CpuState, pc), 9);

    // Normal execution skips the shared memory-fault exit stub. A failed
    // helper call branches to the stub, which returns without overwriting the
    // faulting guest PC stored immediately before the call.
    if (!memory_fault_exits.empty()) {
        const auto skip_fault_stub = out.words().size();
        out.b(0);
        const auto fault_stub = out.words().size();
        for (const auto branch_index : memory_fault_exits) {
            const auto byte_delta =
                (static_cast<std::int64_t>(fault_stub) -
                 static_cast<std::int64_t>(branch_index)) * 4;
            out.patch_b_cond(branch_index, static_cast<std::int32_t>(byte_delta));
        }
        out.b(0); // branch to the generated function epilogue
        const auto end_of_body = out.words().size();
        out.patch_b(skip_fault_stub,
                    static_cast<std::int32_t>((end_of_body - skip_fault_stub) * 4));
    }

    // In dispatcher mode, every direct branch exits through a small stub
    // that publishes its guest destination before returning to the dispatcher.
    if (!dispatcher_branch_exits.empty()) {
        const auto skip_dispatcher_stubs = out.words().size();
        out.b(0);
        std::vector<std::size_t> stub_returns;
        for (const auto& [branch_index, guest_target] : dispatcher_branch_exits) {
            const auto stub_index = out.words().size();
            const auto branch_delta =
                (static_cast<std::int64_t>(stub_index) -
                 static_cast<std::int64_t>(branch_index)) * 4;
            out.patch_b(branch_index, static_cast<std::int32_t>(branch_delta));
            emit_u32(out, 9, guest_target);
            store_cpu_field(out, offsetof(CpuState, pc), 9);
            stub_returns.push_back(out.words().size());
            out.b(0);
        }
        const auto body_end = out.words().size();
        out.patch_b(skip_dispatcher_stubs,
                    static_cast<std::int32_t>((body_end - skip_dispatcher_stubs) * 4));
        for (const auto return_branch : stub_returns) {
            const auto delta = (static_cast<std::int64_t>(body_end) -
                                static_cast<std::int64_t>(return_branch)) * 4;
            out.patch_b(return_branch, static_cast<std::int32_t>(delta));
        }
    }

    // Indirect branches and memory faults leave the translated block with
    // CpuState::pc set to the guest destination or faulting instruction.
    for (const auto branch_index : block_exits) {
        const auto byte_delta =
            (static_cast<std::int64_t>(out.words().size()) -
             static_cast<std::int64_t>(branch_index)) * 4;
        out.patch_b(branch_index, static_cast<std::int32_t>(byte_delta));
    }

    return out.bytes();
}

} // namespace nr360
