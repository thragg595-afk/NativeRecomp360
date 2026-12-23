#pragma once

#include <cstdint>
#include <string>

namespace nr360 {

enum class Op {
    AddImmediate, AddImmediateShifted, AddImmediateCarry, AddImmediateCarryRecord, SubtractFromImmediateCarry, MultiplyImmediate,
    CompareImmediate, CompareLogicalImmediate, CompareRegister, CompareLogicalRegister,
    RotateLeftWordImmediateMask, RotateLeftWordImmediateInsert, RotateLeftWordRegisterMask,
    OrImmediate, OrImmediateShifted, XorImmediate, XorImmediateShifted,
    AndImmediate, AndImmediateShifted,
    MoveFromLinkRegister, MoveToLinkRegister,
    MoveFromConditionRegister, MoveToConditionRegister,
    MoveFromCountRegister, MoveToCountRegister,
    LoadByteZero, LoadHalfwordZero, LoadWordZero, LoadHalfwordAlgebraic, StoreByte, StoreHalfword, StoreWord,
    LoadByteZeroIndexed, LoadHalfwordZeroIndexed, LoadWordZeroIndexed, LoadHalfwordAlgebraicIndexed,
    StoreByteIndexed, StoreHalfwordIndexed, StoreWordIndexed,
    Add, AddCarry, AddExtended, SubtractFromCarry, SubtractFromExtended, AddZeroExtended, AddMinusOneExtended, SubtractFrom, MultiplyLowWord, ShiftLeftWord, ShiftRightWord, Negate,
    ExtendSignHalfword, ExtendSignByte, CountLeadingZerosWord,
    OrRegister, XorRegister, AndRegister, NorRegister, EquivalenceRegister, NandRegister, AndComplementRegister, OrComplementRegister, Branch, BranchConditional, BranchConditionalToLinkRegister, BranchConditionalToCountRegister, Unsupported
};

struct Instruction {
    Op op{Op::Unsupported};
    std::uint8_t rt{};
    std::uint8_t ra{};
    std::uint8_t rb{};
    std::uint8_t crfd{};
    std::uint8_t cr_mask{};
    std::int16_t immediate{};
    std::uint8_t shift{};
    std::uint8_t mask_begin{};
    std::uint8_t mask_end{};
    std::uint32_t branch_target{};
    std::uint8_t branch_options{};
    std::uint8_t condition_bit{};
    bool absolute{};
    bool link{};
    bool record{};
    bool overflow{};
    std::uint32_t raw{};
};

Instruction decode_ppc(std::uint32_t word);
std::string describe(const Instruction& instruction);

} // namespace nr360
