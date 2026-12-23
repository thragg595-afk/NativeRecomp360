#include "nr360/ppc_decoder.hpp"

#include <cassert>
#include <cstdint>

static std::uint32_t m_form(unsigned rs, unsigned ra, unsigned sh, unsigned mb, unsigned me) {
    return (21u << 26) | (rs << 21) | (ra << 16) | (sh << 11) | (mb << 6) | (me << 1);
}

static std::uint32_t x_form(unsigned rt, unsigned ra, unsigned rb, unsigned xo) {
    return (31u << 26) | (rt << 21) | (ra << 16) | (rb << 11) | (xo << 1);
}

int main() {
    const auto addi = nr360::decode_ppc(0x38600001u);
    assert(addi.op == nr360::Op::AddImmediate);
    assert(addi.rt == 3 && addi.ra == 0 && addi.immediate == 1);

    const auto insert = nr360::decode_ppc((20u << 26) | (3u << 21) | (4u << 16) | (8u << 11) | (28u << 6) | (3u << 1));
    assert(insert.op == nr360::Op::RotateLeftWordImmediateInsert);
    assert(insert.rt == 3 && insert.ra == 4 && insert.shift == 8);
    assert(insert.mask_begin == 28 && insert.mask_end == 3 && !insert.record);
    const auto insert_record = nr360::decode_ppc(
        ((20u << 26) | (3u << 21) | (4u << 16) | (8u << 11) | (28u << 6) | (3u << 1)) | 1u);
    assert(insert_record.op == nr360::Op::RotateLeftWordImmediateInsert && insert_record.record);

    const auto rotate_register = nr360::decode_ppc((23u << 26) | (3u << 21) | (4u << 16) | (5u << 11) | (28u << 6) | (3u << 1));
    assert(rotate_register.op == nr360::Op::RotateLeftWordRegisterMask);
    assert(rotate_register.rt == 3 && rotate_register.ra == 4 && rotate_register.rb == 5);
    assert(rotate_register.mask_begin == 28 && rotate_register.mask_end == 3);

    const auto rotate = nr360::decode_ppc(m_form(3, 4, 8, 0, 23));
    assert(rotate.op == nr360::Op::RotateLeftWordImmediateMask);
    assert(rotate.rt == 3 && rotate.ra == 4 && rotate.shift == 8);
    assert(rotate.mask_begin == 0 && rotate.mask_end == 23 && !rotate.record);
    const auto rotate_record = nr360::decode_ppc(m_form(3, 4, 8, 0, 23) | 1u);
    assert(rotate_record.op == nr360::Op::RotateLeftWordImmediateMask && rotate_record.record);

    const auto subfic = nr360::decode_ppc((8u << 26) | (3u << 21) | (4u << 16) | 0xfffeu);
    assert(subfic.op == nr360::Op::SubtractFromImmediateCarry && subfic.rt == 3 && subfic.ra == 4 && subfic.immediate == -2);

    const auto addic = nr360::decode_ppc((12u << 26) | (3u << 21) | (4u << 16) | 0xffffu);
    assert(addic.op == nr360::Op::AddImmediateCarry && addic.rt == 3 && addic.ra == 4 && addic.immediate == -1);
    const auto addic_record = nr360::decode_ppc((13u << 26) | (5u << 21) | (6u << 16) | 7u);
    assert(addic_record.op == nr360::Op::AddImmediateCarryRecord && addic_record.immediate == 7);

    const auto addze = nr360::decode_ppc(x_form(3, 4, 0, 202));
    const auto addze_record = nr360::decode_ppc(x_form(5, 6, 0, 202) | 1u);
    assert(addze.op == nr360::Op::AddZeroExtended && addze.rt == 3 && addze.ra == 4 && !addze.record);
    assert(addze_record.op == nr360::Op::AddZeroExtended && addze_record.record);

    const auto addme = nr360::decode_ppc(x_form(7, 8, 0, 234));
    const auto addme_record = nr360::decode_ppc(x_form(9, 10, 0, 234) | 1u);
    assert(addme.op == nr360::Op::AddMinusOneExtended && addme.rt == 7 && addme.ra == 8 && !addme.record);
    assert(addme_record.op == nr360::Op::AddMinusOneExtended && addme_record.record);

    const auto mulli = nr360::decode_ppc((7u << 26) | (3u << 21) | (4u << 16) | 0xfffeu);
    assert(mulli.op == nr360::Op::MultiplyImmediate);
    assert(mulli.rt == 3 && mulli.ra == 4 && mulli.immediate == -2);

    const auto ori = nr360::decode_ppc(0x60641234u);
    assert(ori.op == nr360::Op::OrImmediate);
    assert(ori.rt == 3 && ori.ra == 4 && static_cast<std::uint16_t>(ori.immediate) == 0x1234);

    const auto andi = nr360::decode_ppc(0x70641234u);
    assert(andi.op == nr360::Op::AndImmediate && andi.rt == 3 && andi.ra == 4);
    assert(static_cast<std::uint16_t>(andi.immediate) == 0x1234u);
    const auto andis = nr360::decode_ppc(0x74641234u);
    assert(andis.op == nr360::Op::AndImmediateShifted && andis.rt == 3 && andis.ra == 4);

    const auto oris = nr360::decode_ppc(0x64641234u);
    assert(oris.op == nr360::Op::OrImmediateShifted);
    assert(oris.rt == 3 && oris.ra == 4);

    const auto xori = nr360::decode_ppc(0x68831234u);
    assert(xori.op == nr360::Op::XorImmediate);
    assert(xori.rt == 4 && xori.ra == 3);

    const auto xoris = nr360::decode_ppc(0x6c831234u);
    assert(xoris.op == nr360::Op::XorImmediateShifted);
    assert(xoris.rt == 4 && xoris.ra == 3);

    const auto lwz = nr360::decode_ppc((32u << 26) | (7u << 21) | (4u << 16) | 0xfffcu);
    assert(lwz.op == nr360::Op::LoadWordZero && lwz.rt == 7 && lwz.ra == 4 && lwz.immediate == -4);

    const auto stw = nr360::decode_ppc((36u << 26) | (7u << 21) | (4u << 16) | 8u);
    assert(stw.op == nr360::Op::StoreWord && stw.immediate == 8);

    assert(nr360::decode_ppc((34u << 26) | (5u << 21) | (3u << 16)).op == nr360::Op::LoadByteZero);
    assert(nr360::decode_ppc((40u << 26) | (5u << 21) | (3u << 16)).op == nr360::Op::LoadHalfwordZero);
    assert(nr360::decode_ppc((42u << 26) | (5u << 21) | (3u << 16) | 2u).op == nr360::Op::LoadHalfwordAlgebraic);
    assert(nr360::decode_ppc((38u << 26) | (5u << 21) | (3u << 16)).op == nr360::Op::StoreByte);
    assert(nr360::decode_ppc((44u << 26) | (5u << 21) | (3u << 16)).op == nr360::Op::StoreHalfword);

    const auto spr_form = [](unsigned reg, unsigned spr, unsigned xo) {
        return (31u << 26) | (reg << 21) | ((spr & 0x1fu) << 16) |
               ((spr & 0x3e0u) << 6) | (xo << 1);
    };
    assert(nr360::decode_ppc(spr_form(3, 8, 339)).op == nr360::Op::MoveFromLinkRegister);
    assert(nr360::decode_ppc(spr_form(4, 8, 467)).op == nr360::Op::MoveToLinkRegister);
    assert(nr360::decode_ppc(spr_form(5, 9, 339)).op == nr360::Op::MoveFromCountRegister);
    assert(nr360::decode_ppc(spr_form(6, 9, 467)).op == nr360::Op::MoveToCountRegister);
    assert(nr360::decode_ppc(spr_form(3, 1, 339)).op == nr360::Op::Unsupported);

    assert(nr360::decode_ppc(x_form(3, 4, 5, 87)).op == nr360::Op::LoadByteZeroIndexed);
    assert(nr360::decode_ppc(x_form(3, 4, 5, 279)).op == nr360::Op::LoadHalfwordZeroIndexed);
    assert(nr360::decode_ppc(x_form(3, 4, 5, 343)).op == nr360::Op::LoadHalfwordAlgebraicIndexed);
    assert(nr360::decode_ppc(x_form(3, 4, 5, 23)).op == nr360::Op::LoadWordZeroIndexed);
    assert(nr360::decode_ppc(x_form(3, 4, 5, 215)).op == nr360::Op::StoreByteIndexed);
    assert(nr360::decode_ppc(x_form(3, 4, 5, 407)).op == nr360::Op::StoreHalfwordIndexed);
    assert(nr360::decode_ppc(x_form(3, 4, 5, 151)).op == nr360::Op::StoreWordIndexed);

    const auto add_overflow = nr360::decode_ppc(x_form(3, 4, 5, 266 | 512));
    const auto add_overflow_record = nr360::decode_ppc(x_form(3, 4, 5, 266 | 512) | 1u);
    assert(add_overflow.op == nr360::Op::Add && add_overflow.overflow && !add_overflow.record);
    assert(add_overflow_record.op == nr360::Op::Add && add_overflow_record.overflow && add_overflow_record.record);
    const auto add = nr360::decode_ppc(x_form(3, 4, 5, 266));
    const auto add_record = nr360::decode_ppc(x_form(3, 4, 5, 266) | 1u);
    assert(add_record.op == nr360::Op::Add && add_record.record);
    assert(add.op == nr360::Op::Add && add.rt == 3 && add.ra == 4 && add.rb == 5);

    const auto slw = nr360::decode_ppc(x_form(3, 4, 5, 24));
    const auto srw = nr360::decode_ppc(x_form(6, 7, 8, 536));
    assert(slw.op == nr360::Op::ShiftLeftWord && slw.rt == 3 && slw.ra == 4 && slw.rb == 5);
    assert(srw.op == nr360::Op::ShiftRightWord && srw.rt == 6 && srw.ra == 7 && srw.rb == 8);
    assert(nr360::decode_ppc(x_form(3, 4, 5, 24) | 1u).record);
    // OE must not alias high-valued non-arithmetic XO instructions.
    assert(nr360::decode_ppc(x_form(6, 7, 8, 536)).op == nr360::Op::ShiftRightWord);
    assert(nr360::decode_ppc(x_form(6, 7, 8, 528)).op == nr360::Op::BranchConditionalToCountRegister);
    assert(nr360::decode_ppc(x_form(17, 18, 0, 922)).op == nr360::Op::ExtendSignHalfword);

    const auto subf = nr360::decode_ppc(x_form(6, 7, 8, 40));
    assert(subf.op == nr360::Op::SubtractFrom);

    assert(nr360::decode_ppc(x_form(3, 4, 5, 235)).op == nr360::Op::MultiplyLowWord);
    assert(nr360::decode_ppc(x_form(3, 4, 0, 104)).op == nr360::Op::Negate);
    const auto exts = nr360::decode_ppc(x_form(17, 18, 0, 922));
    assert(exts.op == nr360::Op::ExtendSignHalfword && exts.rt == 17 && exts.ra == 18);
    const auto extsb = nr360::decode_ppc(x_form(19, 20, 0, 954));
    assert(extsb.op == nr360::Op::ExtendSignByte && extsb.rt == 19 && extsb.ra == 20);
    const auto cntlzw = nr360::decode_ppc(x_form(21, 22, 0, 26));
    assert(cntlzw.op == nr360::Op::CountLeadingZerosWord && cntlzw.rt == 21 && cntlzw.ra == 22);
    assert(nr360::decode_ppc(x_form(3, 4, 5, 124)).op == nr360::Op::NorRegister);
    assert(nr360::decode_ppc(x_form(3, 4, 5, 284)).op == nr360::Op::EquivalenceRegister);
    assert(nr360::decode_ppc(x_form(3, 4, 5, 476)).op == nr360::Op::NandRegister);
    assert(nr360::decode_ppc(x_form(3, 4, 5, 60)).op == nr360::Op::AndComplementRegister);
    assert(nr360::decode_ppc(x_form(3, 4, 5, 412)).op == nr360::Op::OrComplementRegister);
    assert(nr360::decode_ppc(x_form(3, 4, 5, 284) | 1u).record);
    assert(nr360::decode_ppc(x_form(3, 4, 5, 476) | 1u).record);

    const auto bc = nr360::decode_ppc((16u << 26) | (12u << 21) | (2u << 16) | 0xfffcu);
    assert(bc.op == nr360::Op::BranchConditional);
    assert(bc.branch_options == 12 && bc.condition_bit == 2);
    assert(bc.branch_target == 0xfffffffcu);

    const auto cmpi = nr360::decode_ppc((11u << 26) | (2u << 23) | (7u << 16) | 0xfffeu);
    assert(cmpi.op == nr360::Op::CompareImmediate);
    assert(cmpi.crfd == 2 && cmpi.ra == 7 && cmpi.immediate == -2);

    const auto cmpli = nr360::decode_ppc((10u << 26) | (3u << 23) | (9u << 16) | 0xfffeu);
    assert(cmpli.op == nr360::Op::CompareLogicalImmediate);
    assert(cmpli.crfd == 3 && cmpli.ra == 9);
    assert(static_cast<std::uint16_t>(cmpli.immediate) == 0xfffeu);

    const auto mfcr = nr360::decode_ppc(x_form(3, 0, 0, 19));
    const auto mtcrf_word = (31u << 26) | (4u << 21) | (0x81u << 12) | (144u << 1);
    const auto mtcrf = nr360::decode_ppc(mtcrf_word);
    assert(mfcr.op == nr360::Op::MoveFromConditionRegister && mfcr.rt == 3);
    assert(mtcrf.op == nr360::Op::MoveToConditionRegister &&
           mtcrf.rt == 4 && mtcrf.cr_mask == 0x81);

    const auto cmpw = nr360::decode_ppc(x_form(0, 4, 5, 0));
    const auto cmplw = nr360::decode_ppc(x_form(0, 7, 8, 32));
    assert(cmpw.op == nr360::Op::CompareRegister && cmpw.crfd == 0 &&
           cmpw.ra == 4 && cmpw.rb == 5);
    assert(cmplw.op == nr360::Op::CompareLogicalRegister && cmplw.crfd == 0 &&
           cmplw.ra == 7 && cmplw.rb == 8);

    const auto bclr = nr360::decode_ppc(x_form(16, 20, 0, 16));
    assert(bclr.op == nr360::Op::BranchConditionalToLinkRegister);
    assert(bclr.branch_options == 16 && bclr.condition_bit == 20);
    const auto bcctr = nr360::decode_ppc(x_form(20, 0, 0, 528));
    assert(bcctr.op == nr360::Op::BranchConditionalToCountRegister);
    assert(bcctr.branch_options == 20 && bcctr.condition_bit == 0);

    const auto unsupported = nr360::decode_ppc(0xffffffffu);
    assert(unsupported.op == nr360::Op::Unsupported);
}
