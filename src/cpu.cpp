#include "nr360/cpu.hpp"

#include <bit>
#include <stdexcept>
#include <string>

namespace nr360 {
namespace {
std::uint8_t load_be8(const std::vector<std::uint8_t>& mem, std::uint32_t address) {
    if (address >= mem.size()) throw std::out_of_range("PowerPC byte load outside guest memory");
    return mem[address];
}
std::uint16_t load_be16(const std::vector<std::uint8_t>& mem, std::uint32_t address) {
    if ((address & 1u) != 0 || address > mem.size() || mem.size() - address < 2)
        throw std::out_of_range("PowerPC halfword load is unaligned or outside guest memory");
    return static_cast<std::uint16_t>((std::uint16_t(mem[address]) << 8) | mem[address + 1]);
}
void store_be8(std::vector<std::uint8_t>& mem, std::uint32_t address, std::uint8_t value) {
    if (address >= mem.size()) throw std::out_of_range("PowerPC byte store outside guest memory");
    mem[address] = value;
}
void store_be16(std::vector<std::uint8_t>& mem, std::uint32_t address, std::uint16_t value) {
    if ((address & 1u) != 0 || address > mem.size() || mem.size() - address < 2)
        throw std::out_of_range("PowerPC halfword store is unaligned or outside guest memory");
    mem[address] = static_cast<std::uint8_t>(value >> 8);
    mem[address + 1] = static_cast<std::uint8_t>(value);
}
std::uint32_t load_be32(const std::vector<std::uint8_t>& mem, std::uint32_t address) {
    if ((address & 3u) != 0 || address > mem.size() || mem.size() - address < 4)
        throw std::out_of_range("PowerPC lwz address is unaligned or outside guest memory");
    return (std::uint32_t(mem[address]) << 24) | (std::uint32_t(mem[address + 1]) << 16) |
           (std::uint32_t(mem[address + 2]) << 8) | std::uint32_t(mem[address + 3]);
}
void store_be32(std::vector<std::uint8_t>& mem, std::uint32_t address, std::uint32_t value) {
    if ((address & 3u) != 0 || address > mem.size() || mem.size() - address < 4)
        throw std::out_of_range("PowerPC stw address is unaligned or outside guest memory");
    mem[address] = static_cast<std::uint8_t>(value >> 24);
    mem[address + 1] = static_cast<std::uint8_t>(value >> 16);
    mem[address + 2] = static_cast<std::uint8_t>(value >> 8);
    mem[address + 3] = static_cast<std::uint8_t>(value);
}
std::uint32_t base_register(const CpuState& s, std::uint8_t ra) {
    return ra == 0 ? 0u : s.gpr[ra];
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
std::uint32_t unsigned_immediate(const Instruction& i) {
    return static_cast<std::uint16_t>(i.immediate);
}
void set_cr0_from_result(CpuState& state, std::uint32_t value) {
    const auto signed_value = static_cast<std::int32_t>(value);
    const std::uint32_t nibble = (signed_value < 0 ? 8u : (signed_value > 0 ? 4u : 2u)) |
        ((state.xer >> 31) & 1u);
    state.cr = (state.cr & 0x0fffffffu) | (nibble << 28);
}
void set_cr_field(CpuState& state, unsigned field, std::uint32_t nibble) {
    const unsigned shift = 28u - field * 4u;
    state.cr = (state.cr & ~(0xfu << shift)) | ((nibble & 0xfu) << shift);
}
void update_xer_overflow(CpuState& state, bool overflow) {
    state.xer = (state.xer & ~(1u << 30)) | (overflow ? (1u << 30) : 0u);
    if (overflow) state.xer |= 1u << 31; // SO remains set until explicitly cleared.
}
} // namespace

void Interpreter::step(CpuState& state) const {
    const auto read_word = [&](std::uint32_t address) {
        if ((address & 3u) != 0) throw std::out_of_range("PowerPC word load address is unaligned");
        if (guest_memory_) return guest_memory_->read32(address);
        if (vector_memory_) return load_be32(*vector_memory_, address);
        throw std::logic_error("interpreter has no memory backend");
    };
    const auto read_byte = [&](std::uint32_t address) {
        if (guest_memory_) return guest_memory_->read8(address);
        if (vector_memory_) return load_be8(*vector_memory_, address);
        throw std::logic_error("interpreter has no memory backend");
    };
    const auto read_halfword = [&](std::uint32_t address) {
        if ((address & 1u) != 0) throw std::out_of_range("PowerPC halfword load address is unaligned");
        if (guest_memory_) return guest_memory_->read16(address);
        if (vector_memory_) return load_be16(*vector_memory_, address);
        throw std::logic_error("interpreter has no memory backend");
    };
    const auto write_byte = [&](std::uint32_t address, std::uint8_t value) {
        if (guest_memory_) { guest_memory_->write8(address, value); return; }
        if (vector_memory_) { store_be8(*vector_memory_, address, value); return; }
        throw std::logic_error("interpreter has no memory backend");
    };
    const auto write_halfword = [&](std::uint32_t address, std::uint16_t value) {
        if ((address & 1u) != 0) throw std::out_of_range("PowerPC halfword store address is unaligned");
        if (guest_memory_) { guest_memory_->write16(address, value); return; }
        if (vector_memory_) { store_be16(*vector_memory_, address, value); return; }
        throw std::logic_error("interpreter has no memory backend");
    };
    const auto write_word = [&](std::uint32_t address, std::uint32_t value) {
        if ((address & 3u) != 0) throw std::out_of_range("PowerPC word store address is unaligned");
        if (guest_memory_) {
            guest_memory_->write32(address, value);
            return;
        }
        if (vector_memory_) {
            store_be32(*vector_memory_, address, value);
            return;
        }
        throw std::logic_error("interpreter has no memory backend");
    };
    const auto instruction = decode_ppc(read_word(state.pc));
    const std::uint32_t current_pc = state.pc;
    bool pc_written = false;

    switch (instruction.op) {
    case Op::CompareImmediate: {
        const auto lhs = static_cast<std::int32_t>(state.gpr[instruction.ra]);
        const auto rhs = static_cast<std::int32_t>(instruction.immediate);
        const std::uint32_t result = (lhs < rhs ? 8u : (lhs > rhs ? 4u : 2u)) |
            ((state.xer >> 31) & 1u);
        set_cr_field(state, instruction.crfd, result);
        break;
    }
    case Op::CompareLogicalImmediate: {
        const auto lhs = state.gpr[instruction.ra];
        const auto rhs = unsigned_immediate(instruction);
        const std::uint32_t result = (lhs < rhs ? 8u : (lhs > rhs ? 4u : 2u)) |
            ((state.xer >> 31) & 1u);
        set_cr_field(state, instruction.crfd, result);
        break;
    }
    case Op::CompareRegister: {
        const auto lhs = static_cast<std::int32_t>(state.gpr[instruction.ra]);
        const auto rhs = static_cast<std::int32_t>(state.gpr[instruction.rb]);
        const std::uint32_t result = (lhs < rhs ? 8u : (lhs > rhs ? 4u : 2u)) |
            ((state.xer >> 31) & 1u);
        set_cr_field(state, instruction.crfd, result);
        break;
    }
    case Op::CompareLogicalRegister: {
        const auto lhs = state.gpr[instruction.ra];
        const auto rhs = state.gpr[instruction.rb];
        const std::uint32_t result = (lhs < rhs ? 8u : (lhs > rhs ? 4u : 2u)) |
            ((state.xer >> 31) & 1u);
        set_cr_field(state, instruction.crfd, result);
        break;
    }
    case Op::AddImmediate:
        state.gpr[instruction.rt] = base_register(state, instruction.ra) + static_cast<std::int32_t>(instruction.immediate); break;
    case Op::SubtractFromImmediateCarry: {
        const auto lhs = static_cast<std::uint32_t>(static_cast<std::int32_t>(instruction.immediate));
        const auto rhs = state.gpr[instruction.ra];
        state.gpr[instruction.rt] = lhs - rhs;
        state.xer = (state.xer & ~(1u << 29)) | ((lhs >= rhs) ? (1u << 29) : 0u);
        break;
    }
    case Op::AddImmediateCarry:
    case Op::AddImmediateCarryRecord: {
        const auto lhs = state.gpr[instruction.ra];
        const auto rhs = static_cast<std::uint32_t>(static_cast<std::int32_t>(instruction.immediate));
        const std::uint64_t sum = std::uint64_t(lhs) + rhs;
        state.gpr[instruction.rt] = static_cast<std::uint32_t>(sum);
        state.xer = (state.xer & ~(1u << 29)) | ((sum >> 32) ? (1u << 29) : 0u);
        if (instruction.op == Op::AddImmediateCarryRecord) set_cr0_from_result(state, state.gpr[instruction.rt]);
        break;
    }
    case Op::AddImmediateShifted:
        state.gpr[instruction.rt] = base_register(state, instruction.ra) + (static_cast<std::uint32_t>(static_cast<std::int32_t>(instruction.immediate)) << 16); break;
    case Op::RotateLeftWordImmediateInsert:
    case Op::RotateLeftWordImmediateMask:
    case Op::RotateLeftWordRegisterMask: {
        const auto shift = instruction.op == Op::RotateLeftWordRegisterMask
            ? (state.gpr[instruction.rb] & 31u) : instruction.shift;
        const auto mask = ppc_mask(instruction.mask_begin, instruction.mask_end);
        const auto rotated = std::rotl(state.gpr[instruction.rt], static_cast<int>(shift));
        const auto result = instruction.op == Op::RotateLeftWordImmediateInsert
            ? ((state.gpr[instruction.ra] & ~mask) | (rotated & mask))
            : (rotated & mask);
        state.gpr[instruction.ra] = result;
        if (instruction.record) set_cr0_from_result(state, result);
        break;
    }
    case Op::MultiplyImmediate:
        state.gpr[instruction.rt] = state.gpr[instruction.ra] * static_cast<std::uint32_t>(static_cast<std::int32_t>(instruction.immediate)); break;
    case Op::OrImmediate: state.gpr[instruction.ra] = state.gpr[instruction.rt] | unsigned_immediate(instruction); break;
    case Op::OrImmediateShifted: state.gpr[instruction.ra] = state.gpr[instruction.rt] | (unsigned_immediate(instruction) << 16); break;
    case Op::XorImmediate: state.gpr[instruction.ra] = state.gpr[instruction.rt] ^ unsigned_immediate(instruction); break;
    case Op::XorImmediateShifted: state.gpr[instruction.ra] = state.gpr[instruction.rt] ^ (unsigned_immediate(instruction) << 16); break;
    case Op::AndImmediate:
    case Op::AndImmediateShifted: {
        const auto mask = instruction.op == Op::AndImmediate
            ? unsigned_immediate(instruction) : (unsigned_immediate(instruction) << 16);
        const auto result = state.gpr[instruction.rt] & mask;
        state.gpr[instruction.ra] = result;
        const std::uint32_t cr0 = (result == 0 ? 2u : 4u) |
            ((state.xer >> 31) & 1u);
        set_cr_field(state, 0, cr0);
        break;
    }
    case Op::LoadByteZero: {
        const auto address = base_register(state, instruction.ra) + static_cast<std::int32_t>(instruction.immediate);
        state.gpr[instruction.rt] = read_byte(address); break;
    }
    case Op::LoadHalfwordZero: {
        const auto address = base_register(state, instruction.ra) + static_cast<std::int32_t>(instruction.immediate);
        state.gpr[instruction.rt] = read_halfword(address); break;
    }
    case Op::LoadHalfwordAlgebraic: {
        const auto address = base_register(state, instruction.ra) + static_cast<std::int32_t>(instruction.immediate);
        state.gpr[instruction.rt] = static_cast<std::uint32_t>(static_cast<std::int32_t>(static_cast<std::int16_t>(read_halfword(address))));
        break;
    }
    case Op::StoreByte: {
        const auto address = base_register(state, instruction.ra) + static_cast<std::int32_t>(instruction.immediate);
        write_byte(address, static_cast<std::uint8_t>(state.gpr[instruction.rt])); break;
    }
    case Op::StoreHalfword: {
        const auto address = base_register(state, instruction.ra) + static_cast<std::int32_t>(instruction.immediate);
        write_halfword(address, static_cast<std::uint16_t>(state.gpr[instruction.rt])); break;
    }
    case Op::LoadWordZero: {
        const auto address = base_register(state, instruction.ra) + static_cast<std::int32_t>(instruction.immediate);
        state.gpr[instruction.rt] = read_word(address); break;
    }
    case Op::StoreWord: {
        const auto address = base_register(state, instruction.ra) + static_cast<std::int32_t>(instruction.immediate);
        write_word(address, state.gpr[instruction.rt]); break;
    }
    case Op::LoadByteZeroIndexed:
        state.gpr[instruction.rt] = read_byte(base_register(state, instruction.ra) + state.gpr[instruction.rb]); break;
    case Op::LoadHalfwordZeroIndexed:
        state.gpr[instruction.rt] = read_halfword(base_register(state, instruction.ra) + state.gpr[instruction.rb]); break;
    case Op::LoadHalfwordAlgebraicIndexed:
        state.gpr[instruction.rt] = static_cast<std::uint32_t>(static_cast<std::int32_t>(static_cast<std::int16_t>(read_halfword(base_register(state, instruction.ra) + state.gpr[instruction.rb])))); break;
    case Op::LoadWordZeroIndexed:
        state.gpr[instruction.rt] = read_word(base_register(state, instruction.ra) + state.gpr[instruction.rb]); break;
    case Op::StoreByteIndexed:
        write_byte(base_register(state, instruction.ra) + state.gpr[instruction.rb], static_cast<std::uint8_t>(state.gpr[instruction.rt])); break;
    case Op::StoreHalfwordIndexed:
        write_halfword(base_register(state, instruction.ra) + state.gpr[instruction.rb], static_cast<std::uint16_t>(state.gpr[instruction.rt])); break;
    case Op::StoreWordIndexed:
        write_word(base_register(state, instruction.ra) + state.gpr[instruction.rb], state.gpr[instruction.rt]); break;
    case Op::MoveFromConditionRegister: state.gpr[instruction.rt] = state.cr; break;
    case Op::MoveToConditionRegister:
        for (unsigned field = 0; field < 8; ++field) {
            if ((instruction.cr_mask & (1u << (7u - field))) == 0) continue;
            const unsigned shift = 28u - field * 4u;
            set_cr_field(state, field, (state.gpr[instruction.rt] >> shift) & 0x0fu);
        }
        break;
    case Op::MoveFromLinkRegister: state.gpr[instruction.rt] = state.lr; break;
    case Op::MoveToLinkRegister: state.lr = state.gpr[instruction.rt]; break;
    case Op::MoveFromCountRegister: state.gpr[instruction.rt] = state.ctr; break;
    case Op::MoveToCountRegister: state.ctr = state.gpr[instruction.rt]; break;
    case Op::AddZeroExtended: {
        const std::uint32_t source = state.gpr[instruction.ra];
        const std::uint32_t carry_in = (state.xer >> 29) & 1u;
        const std::uint64_t sum = std::uint64_t(source) + carry_in;
        state.gpr[instruction.rt] = static_cast<std::uint32_t>(sum);
        state.xer = (state.xer & ~(1u << 29)) | ((sum >> 32) ? (1u << 29) : 0u);
        if (instruction.overflow) {
            const auto signed_sum = std::int64_t(static_cast<std::int32_t>(source)) + carry_in;
            update_xer_overflow(state, signed_sum > INT32_MAX || signed_sum < INT32_MIN);
        }
        if (instruction.record) set_cr0_from_result(state, state.gpr[instruction.rt]);
        break;
    }
    case Op::AddMinusOneExtended: {
        const std::uint32_t source = state.gpr[instruction.ra];
        const std::uint32_t carry_in = (state.xer >> 29) & 1u;
        const std::uint64_t sum = std::uint64_t(source) + 0xffffffffull + carry_in;
        state.gpr[instruction.rt] = static_cast<std::uint32_t>(sum);
        state.xer = (state.xer & ~(1u << 29)) | ((sum >> 32) ? (1u << 29) : 0u);
        if (instruction.overflow) {
            const auto signed_sum = std::int64_t(static_cast<std::int32_t>(source)) - 1 + carry_in;
            update_xer_overflow(state, signed_sum > INT32_MAX || signed_sum < INT32_MIN);
        }
        if (instruction.record) set_cr0_from_result(state, state.gpr[instruction.rt]);
        break;
    }
    case Op::AddCarry:
    case Op::AddExtended: {
        const std::uint32_t lhs_bits = state.gpr[instruction.ra];
        const std::uint32_t rhs_bits = state.gpr[instruction.rb];
        const std::uint64_t carry_in = instruction.op == Op::AddExtended
            ? ((state.xer >> 29) & 1u) : 0u;
        const std::uint64_t sum = std::uint64_t(lhs_bits) + rhs_bits + carry_in;
        const auto result = static_cast<std::uint32_t>(sum);
        state.gpr[instruction.rt] = result;
        state.xer = (state.xer & ~(1u << 29)) |
                    ((sum >> 32) ? (1u << 29) : 0u);
        if (instruction.overflow) {
            const auto lhs = static_cast<std::int32_t>(lhs_bits);
            const auto rhs = static_cast<std::int32_t>(rhs_bits);
            const auto signed_sum = std::int64_t(lhs) + rhs + static_cast<std::int64_t>(carry_in);
            update_xer_overflow(state, signed_sum > INT32_MAX || signed_sum < INT32_MIN);
        }
        if (instruction.record) set_cr0_from_result(state, result);
        break;
    }
    case Op::SubtractFromCarry:
    case Op::SubtractFromExtended: {
        const std::uint32_t lhs = state.gpr[instruction.rb];
        const std::uint32_t rhs = state.gpr[instruction.ra];
        const std::uint32_t carry_in = instruction.op == Op::SubtractFromExtended
            ? ((state.xer >> 29) & 1u) : 1u;
        state.gpr[instruction.rt] = lhs - rhs - 1u + carry_in;
        const bool carry_out = carry_in != 0 ? lhs >= rhs : lhs > rhs;
        state.xer = (state.xer & ~(1u << 29)) |
                    (carry_out ? (1u << 29) : 0u);
        if (instruction.overflow) {
            const auto signed_lhs = static_cast<std::int32_t>(lhs);
            const auto signed_rhs = static_cast<std::int32_t>(rhs);
            const auto signed_result = std::int64_t(signed_lhs) - signed_rhs - 1 +
                                       static_cast<std::int64_t>(carry_in);
            update_xer_overflow(state, signed_result > INT32_MAX || signed_result < INT32_MIN);
        }
        if (instruction.record) set_cr0_from_result(state, state.gpr[instruction.rt]);
        break;
    }
    case Op::Add: {
        const std::uint32_t lhs = state.gpr[instruction.ra];
        const std::uint32_t rhs = state.gpr[instruction.rb];
        const std::uint32_t result = lhs + rhs;
        state.gpr[instruction.rt] = result;
        if (instruction.overflow) {
            const bool overflow = ((~(lhs ^ rhs) & (lhs ^ result)) >> 31) != 0;
            state.xer = (state.xer & ~(1u << 30)) |
                        (overflow ? (1u << 30) : 0u);
            if (overflow) state.xer |= (1u << 31); // SO is sticky.
        }
        if (instruction.record) set_cr0_from_result(state, result);
        break;
    }
    case Op::SubtractFrom: {
        const auto lhs = state.gpr[instruction.rb];
        const auto rhs = state.gpr[instruction.ra];
        const auto result = lhs - rhs;
        state.gpr[instruction.rt] = result;
        if (instruction.overflow) {
            const auto signed_result = std::int64_t(static_cast<std::int32_t>(lhs)) -
                                       static_cast<std::int32_t>(rhs);
            update_xer_overflow(state, signed_result > INT32_MAX || signed_result < INT32_MIN);
        }
        if (instruction.record) set_cr0_from_result(state, result);
        break;
    }
    case Op::MultiplyLowWord: {
        const auto lhs = static_cast<std::int32_t>(state.gpr[instruction.ra]);
        const auto rhs = static_cast<std::int32_t>(state.gpr[instruction.rb]);
        const auto product = std::int64_t(lhs) * rhs;
        state.gpr[instruction.rt] = static_cast<std::uint32_t>(product);
        if (instruction.overflow)
            update_xer_overflow(state, product > INT32_MAX || product < INT32_MIN);
        if (instruction.record) set_cr0_from_result(state, state.gpr[instruction.rt]);
        break;
    }
    case Op::Negate: {
        const auto source = static_cast<std::int32_t>(state.gpr[instruction.ra]);
        state.gpr[instruction.rt] = 0u - state.gpr[instruction.ra];
        if (instruction.overflow) update_xer_overflow(state, source == INT32_MIN);
        if (instruction.record) set_cr0_from_result(state, state.gpr[instruction.rt]);
        break;
    }
    case Op::ExtendSignHalfword:
        state.gpr[instruction.ra] = static_cast<std::uint32_t>(static_cast<std::int32_t>(static_cast<std::int16_t>(state.gpr[instruction.rt] & 0xffffu)));
        if (instruction.record) set_cr0_from_result(state, state.gpr[instruction.ra]);
        break;
    case Op::ExtendSignByte:
        state.gpr[instruction.ra] = static_cast<std::uint32_t>(static_cast<std::int32_t>(static_cast<std::int8_t>(state.gpr[instruction.rt] & 0xffu)));
        if (instruction.record) set_cr0_from_result(state, state.gpr[instruction.ra]);
        break;
    case Op::CountLeadingZerosWord:
        state.gpr[instruction.ra] = static_cast<std::uint32_t>(std::countl_zero(state.gpr[instruction.rt]));
        if (instruction.record) set_cr0_from_result(state, state.gpr[instruction.ra]);
        break;
    case Op::OrRegister:
    case Op::XorRegister:
    case Op::AndRegister:
    case Op::NorRegister:
    case Op::EquivalenceRegister:
    case Op::NandRegister:
    case Op::AndComplementRegister:
    case Op::OrComplementRegister: {
        const auto lhs = state.gpr[instruction.rt];
        const auto rhs = state.gpr[instruction.rb];
        std::uint32_t result = 0;
        switch (instruction.op) {
        case Op::OrRegister: result = lhs | rhs; break;
        case Op::XorRegister: result = lhs ^ rhs; break;
        case Op::AndRegister: result = lhs & rhs; break;
        case Op::NorRegister: result = ~(lhs | rhs); break;
        case Op::EquivalenceRegister: result = ~(lhs ^ rhs); break;
        case Op::NandRegister: result = ~(lhs & rhs); break;
        case Op::AndComplementRegister: result = lhs & ~rhs; break;
        case Op::OrComplementRegister: result = lhs | ~rhs; break;
        default: break;
        }
        state.gpr[instruction.ra] = result;
        if (instruction.record) set_cr0_from_result(state, result);
        break;
    }
    case Op::ShiftLeftWord:
    case Op::ShiftRightWord: {
        const auto shift = state.gpr[instruction.rb] & 0x3fu;
        const auto source = state.gpr[instruction.rt];
        const auto result = shift >= 32u ? 0u :
            (instruction.op == Op::ShiftLeftWord ? source << shift : source >> shift);
        state.gpr[instruction.ra] = result;
        if (instruction.record) set_cr0_from_result(state, result);
        break;
    }
    case Op::Branch:
        if (instruction.link) state.lr = current_pc + 4;
        state.pc = instruction.absolute ? instruction.branch_target : current_pc + instruction.branch_target;
        pc_written = true;
        break;
    case Op::BranchConditional:
    case Op::BranchConditionalToLinkRegister:
    case Op::BranchConditionalToCountRegister: {
        const auto bo = instruction.branch_options;
        const bool is_count_branch = instruction.op == Op::BranchConditionalToCountRegister;
        if (is_count_branch && (bo & 0x04u) == 0)
            throw std::runtime_error("bcctr requires BO[2] = 1; CTR cannot be decremented by bcctr");
        const std::uint32_t indirect_target = instruction.op == Op::BranchConditionalToLinkRegister
            ? state.lr : state.ctr;
        bool ctr_ok = true;
        if (!is_count_branch && (bo & 0x04u) == 0) {
            --state.ctr;
            ctr_ok = ((state.ctr != 0) != ((bo & 0x02u) != 0));
        }
        const bool cr_bit = ((state.cr >> (31u - instruction.condition_bit)) & 1u) != 0;
        const bool cond_ok = ((bo & 0x10u) != 0) || (cr_bit == ((bo & 0x08u) != 0));
        if (instruction.link) state.lr = current_pc + 4;
        if (ctr_ok && cond_ok) {
            if (instruction.op == Op::BranchConditionalToLinkRegister || is_count_branch)
                state.pc = indirect_target & ~3u;
            else
                state.pc = instruction.absolute ? instruction.branch_target : current_pc + instruction.branch_target;
            pc_written = true;
        }
        break;
    }
    case Op::Unsupported:
        throw std::runtime_error("Unsupported PowerPC instruction at guest PC " + std::to_string(current_pc));
    }
    if (!pc_written) state.pc = current_pc + 4u;
}

} // namespace nr360
