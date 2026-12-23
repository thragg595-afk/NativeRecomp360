#include "nr360/arm64_emitter.hpp"
#include "nr360/xex.hpp"

#include <cassert>
#include <fstream>
#include <stdexcept>
#include <string>
#include <vector>

int main() {
    using namespace nr360;

    // The text emitter must never silently turn unsupported operations into empty code.
    for (const auto op : {Op::EquivalenceRegister, Op::NandRegister,
                          Op::AndComplementRegister, Op::OrComplementRegister,
                          Op::CompareRegister, Op::RotateLeftWordRegisterMask,
                          Op::MoveFromConditionRegister, Op::MoveToConditionRegister}) {
        Instruction unsupported{};
        unsupported.op = op;
        bool rejected = false;
        try { (void)emit_arm64(unsupported); }
        catch (const std::runtime_error&) { rejected = true; }
        assert(rejected);
    }
    Instruction overflow_add{};
    overflow_add.op = Op::Add; overflow_add.overflow = true;
    bool rejected_oe = false;
    try { (void)emit_arm64(overflow_add); }
    catch (const std::runtime_error&) { rejected_oe = true; }
    assert(rejected_oe);
    Instruction record_rotate{};
    record_rotate.op = Op::RotateLeftWordImmediateMask;
    record_rotate.record = true;
    bool rejected_record_rotate = false;
    try { (void)emit_arm64(record_rotate); }
    catch (const std::runtime_error&) { rejected_record_rotate = true; }
    assert(rejected_record_rotate);

    Instruction add{};
    add.op = Op::Add;
    add.rt = 3; add.ra = 4; add.rb = 5;
    assert(emit_arm64(add) ==
        "    ldr w9, [x19, #16]\n"
        "    ldr w10, [x19, #20]\n"
        "    add w11, w9, w10\n"
        "    str w11, [x19, #12]\n");

    Instruction addze{};
    addze.op = Op::AddZeroExtended; addze.rt = 3; addze.ra = 4;
    const auto addze_asm = emit_arm64(addze);
    assert(addze_asm.find("ubfx w10, w10, #29, #1\n") != std::string::npos);
    assert(addze_asm.find("adds w11, w9, w10\n") != std::string::npos);
    assert(addze_asm.find("bfi w13, w12, #29, #1\n") != std::string::npos);
    Instruction addze_record = addze; addze_record.record = true;
    assert(emit_arm64(addze_record).find("bfi w15, w12, #28, #4\n") != std::string::npos);

    Instruction addme{};
    addme.op = Op::AddMinusOneExtended; addme.rt = 3; addme.ra = 4;
    const auto addme_asm = emit_arm64(addme);
    assert(addme_asm.find("eor w10, w10, #1\n") != std::string::npos);
    assert(addme_asm.find("subs w11, w9, w10\n") != std::string::npos);
    assert(addme_asm.find("cset w12, hs\n") != std::string::npos);
    assert(addme_asm.find("bfi w13, w12, #29, #1\n") != std::string::npos);
    Instruction addme_record = addme; addme_record.record = true;
    assert(emit_arm64(addme_record).find("bfi w15, w12, #28, #4\n") != std::string::npos);

    Instruction add_record = add;
    add_record.record = true;
    const auto add_record_asm = emit_arm64(add_record);
    assert(add_record_asm.find("cmp w11, wzr\n") != std::string::npos);
    assert(add_record_asm.find("bfi w15, w12, #28, #4\n") != std::string::npos);

    Instruction subfic{};
    subfic.op = Op::SubtractFromImmediateCarry; subfic.rt = 3; subfic.ra = 4; subfic.immediate = -2;
    const auto subfic_asm = emit_arm64(subfic);
    assert(subfic_asm.find("subs w11, w9, w10\n") != std::string::npos);
    assert(subfic_asm.find("cset w12, hs\n") != std::string::npos);
    assert(subfic_asm.find("bfi w13, w12, #29, #1\n") != std::string::npos);

    Instruction addic{};
    addic.op = Op::AddImmediateCarry; addic.rt = 3; addic.ra = 4; addic.immediate = -1;
    const auto addic_asm = emit_arm64(addic);
    assert(addic_asm.find("adds w11, w9, w10\n") != std::string::npos);
    assert(addic_asm.find("cset w12, hs\n") != std::string::npos);
    assert(addic_asm.find("bfi w13, w12, #29, #1\n") != std::string::npos);
    Instruction addic_record = addic; addic_record.op = Op::AddImmediateCarryRecord;
    const auto addic_record_asm = emit_arm64(addic_record);
    assert(addic_record_asm.find("bfi w15, w12, #28, #4\n") != std::string::npos);

    Instruction addi{};
    addi.op = Op::AddImmediate;
    addi.rt = 0; addi.ra = 0; addi.immediate = -1;
    assert(emit_arm64(addi) ==
        "    mov w9, wzr\n"
        "    ldr w10, =-1\n"
        "    add w11, w9, w10\n"
        "    str w11, [x19, #0]\n");

    Instruction rotate{};
    rotate.op = Op::RotateLeftWordImmediateMask;
    rotate.rt = 3; rotate.ra = 4; rotate.shift = 8;
    rotate.mask_begin = 0; rotate.mask_end = 23;
    assert(emit_arm64(rotate) ==
        "    ldr w9, [x19, #12]\n"
        "    ror w10, w9, #24\n"
        "    ldr w12, =4294967040\n"
        "    and w11, w10, w12\n"
        "    str w11, [x19, #16]\n");

    Instruction insert{};
    insert.op = Op::RotateLeftWordImmediateInsert;
    insert.rt = 3; insert.ra = 4; insert.shift = 4;
    insert.mask_begin = 28; insert.mask_end = 3;
    assert(emit_arm64(insert) ==
        "    ldr w9, [x19, #12]\n"
        "    ldr w10, [x19, #16]\n"
        "    ror w13, w9, #28\n"
        "    ldr w12, =4026531855\n"
        "    and w13, w13, w12\n"
        "    bic w10, w10, w12\n"
        "    orr w11, w10, w13\n"
        "    str w11, [x19, #16]\n");

    Instruction mulli{};
    mulli.op = Op::MultiplyImmediate;
    mulli.rt = 6; mulli.ra = 7; mulli.immediate = -3;
    assert(emit_arm64(mulli) ==
        "    ldr w9, [x19, #28]\n"
        "    ldr w10, =-3\n"
        "    mul w11, w9, w10\n"
        "    str w11, [x19, #24]\n");

    Instruction exts{};
    exts.op = Op::ExtendSignHalfword;
    exts.rt = 17; exts.ra = 18;
    assert(emit_arm64(exts) ==
        "    ldr w9, [x19, #68]\n"
        "    sxth w11, w9\n"
        "    str w11, [x19, #72]\n");

    Instruction extsb{};
    extsb.op = Op::ExtendSignByte;
    extsb.rt = 19; extsb.ra = 20;
    assert(emit_arm64(extsb) ==
        "    ldr w9, [x19, #76]\n"
        "    sxtb w11, w9\n"
        "    str w11, [x19, #80]\n");

    Instruction cntlzw{};
    cntlzw.op = Op::CountLeadingZerosWord;
    cntlzw.rt = 21; cntlzw.ra = 22;
    assert(emit_arm64(cntlzw) ==
        "    ldr w9, [x19, #84]\n"
        "    clz w11, w9\n"
        "    str w11, [x19, #88]\n");


    Instruction cmpwi{};
    cmpwi.op = Op::CompareImmediate;
    cmpwi.ra = 6; cmpwi.crfd = 2; cmpwi.immediate = -5;
    assert(emit_arm64(cmpwi) ==
        "    ldr w9, [x19, #24]\n"
        "    ldr w10, =-5\n"
        "    cmp w9, w10\n"
        "    cset w11, lt\n"
        "    cset w14, gt\n"
        "    cset w15, eq\n"
        "    lsl w11, w11, #3\n"
        "    lsl w14, w14, #2\n"
        "    lsl w15, w15, #1\n"
        "    orr w11, w11, w14\n"
        "    orr w11, w11, w15\n"
        "    ldr w13, [x21]\n"
        "    ubfx w13, w13, #31, #1\n"
        "    orr w11, w11, w13\n"
        "    ldr w12, [x20]\n"
        "    bfi w12, w11, #20, #4\n"
        "    str w12, [x20]\n");

    Instruction cmplwi{};
    cmplwi.op = Op::CompareLogicalImmediate;
    cmplwi.ra = 3; cmplwi.crfd = 0; cmplwi.immediate = -1;
    const auto unsigned_compare = emit_arm64(cmplwi);
    assert(unsigned_compare.find("ldr w10, =65535\n") != std::string::npos);
    assert(unsigned_compare.find("cset w11, lo\n") != std::string::npos);
    assert(unsigned_compare.find("cset w14, hi\n") != std::string::npos);
    assert(unsigned_compare.find("bfi w12, w11, #28, #4\n") != std::string::npos);

    Instruction andi{};
    andi.op = Op::AndImmediate;
    andi.rt = 3; andi.ra = 4; andi.immediate = static_cast<std::int16_t>(0x1234);
    const auto andi_asm = emit_arm64(andi);
    assert(andi_asm.find("and w11, w9, w10\n") != std::string::npos);
    assert(andi_asm.find("bfi w15, w12, #28, #4\n") != std::string::npos);

    Instruction andis = andi;
    andis.op = Op::AndImmediateShifted;
    const auto andis_asm = emit_arm64(andis);
    assert(andis_asm.find("lsl w10, w10, #16\n") != std::string::npos);
    assert(andis_asm.find("and w11, w9, w10\n") != std::string::npos);

    Instruction mflr{};
    mflr.op = Op::MoveFromLinkRegister; mflr.rt = 3;
    assert(emit_arm64(mflr) == "    ldr w11, [x23]\n    str w11, [x19, #12]\n");
    Instruction mtlr{};
    mtlr.op = Op::MoveToLinkRegister; mtlr.rt = 4;
    assert(emit_arm64(mtlr) == "    ldr w11, [x19, #16]\n    str w11, [x23]\n");
    Instruction mfctr{};
    mfctr.op = Op::MoveFromCountRegister; mfctr.rt = 5;
    assert(emit_arm64(mfctr) == "    ldr w11, [x24]\n    str w11, [x19, #20]\n");
    Instruction mtctr{};
    mtctr.op = Op::MoveToCountRegister; mtctr.rt = 6;
    assert(emit_arm64(mtctr) == "    ldr w11, [x19, #24]\n    str w11, [x24]\n");

    Instruction lbzx{}; lbzx.op = Op::LoadByteZeroIndexed; lbzx.rt = 3; lbzx.ra = 4; lbzx.rb = 5;
    const auto lbzx_asm = emit_arm64(lbzx);
    assert(lbzx_asm.find("add w12, w9, w10\n") != std::string::npos);
    assert(lbzx_asm.find("ldrb w11, [x22, w12, uxtw]\n") != std::string::npos);
    Instruction lhzx = lbzx; lhzx.op = Op::LoadHalfwordZeroIndexed;
    const auto lhzx_asm = emit_arm64(lhzx);
    assert(lhzx_asm.find("rev16 w11, w11\n") != std::string::npos);
    Instruction lhax = lbzx; lhax.op = Op::LoadHalfwordAlgebraicIndexed;
    const auto lhax_asm = emit_arm64(lhax);
    assert(lhax_asm.find("rev16 w11, w11\n    sxth w11, w11\n") != std::string::npos);
    Instruction lwzx = lbzx; lwzx.op = Op::LoadWordZeroIndexed;
    const auto lwzx_asm = emit_arm64(lwzx);
    assert(lwzx_asm.find("rev w11, w11\n") != std::string::npos);
    Instruction stbx = lbzx; stbx.op = Op::StoreByteIndexed;
    assert(emit_arm64(stbx).find("strb w11, [x22, w12, uxtw]\n") != std::string::npos);
    Instruction sthx = lbzx; sthx.op = Op::StoreHalfwordIndexed;
    assert(emit_arm64(sthx).find("rev16 w11, w11\n") != std::string::npos);
    Instruction stwx = lbzx; stwx.op = Op::StoreWordIndexed;
    assert(emit_arm64(stwx).find("rev w11, w11\n") != std::string::npos);

    Instruction nor{};
    nor.op = Op::NorRegister;
    nor.rt = 2; nor.ra = 3; nor.rb = 4;
    assert(emit_arm64(nor) ==
        "    ldr w9, [x19, #8]\n"
        "    ldr w10, [x19, #16]\n"
        "    orr w11, w9, w10\n"
        "    mvn w11, w11\n"
        "    str w11, [x19, #12]\n");

    Instruction lwz{};
    lwz.op = Op::LoadWordZero;
    lwz.rt = 5; lwz.ra = 6; lwz.immediate = -16;
    assert(emit_arm64(lwz) ==
        "    ldr w9, [x19, #24]\n"
        "    ldr w10, =-16\n"
        "    add w12, w9, w10\n"
        "    ldr w11, [x22, w12, uxtw]\n"
        "    rev w11, w11\n"
        "    str w11, [x19, #20]\n");

    Instruction stw{};
    stw.op = Op::StoreWord;
    stw.rt = 7; stw.ra = 0; stw.immediate = 32;
    assert(emit_arm64(stw) ==
        "    mov w9, wzr\n"
        "    ldr w10, =32\n"
        "    add w12, w9, w10\n"
        "    ldr w11, [x19, #28]\n"
        "    rev w11, w11\n"
        "    str w11, [x22, w12, uxtw]\n");


    Instruction branch{};
    branch.op = Op::Branch;
    branch.branch_target = 8;
    branch.link = true;
    Instruction block_addi{};
    block_addi.op = Op::AddImmediate;
    block_addi.rt = 1; block_addi.ra = 0; block_addi.immediate = 7;
    const auto branch_block = emit_arm64_block({branch, block_addi, block_addi}, 0x1000);
    assert(branch_block.find(".Lnr360_guest_00001000:\n") != std::string::npos);
    assert(branch_block.find("ldr w9, =4100\n    str w9, [x23]\n") != std::string::npos);
    assert(branch_block.find("b .Lnr360_guest_00001008\n") != std::string::npos);

    bool wrapped_block_rejected = false;
    try {
        (void)emit_arm64_block({block_addi, block_addi}, 0xfffffffcu);
    } catch (const std::invalid_argument&) {
        wrapped_block_rejected = true;
    }
    assert(wrapped_block_rejected);

    Instruction bc{};
    bc.op = Op::BranchConditional;
    bc.branch_target = 8;
    bc.branch_options = 0;
    bc.condition_bit = 2;
    bc.link = true;
    const auto conditional_block = emit_arm64_block({bc, block_addi, block_addi}, 0x2000);
    assert(conditional_block.find("ldr w9, [x24]\n    sub w9, w9, #1\n") != std::string::npos);
    assert(conditional_block.find("cbz w9, .Lnr360_bc_skip_0\n") != std::string::npos);
    assert(conditional_block.find("ubfx w10, w9, #29, #1\n") != std::string::npos);
    assert(conditional_block.find("cbnz w10, .Lnr360_bc_skip_0\n") != std::string::npos);
    assert(conditional_block.find("b .Lnr360_guest_00002008\n") != std::string::npos);

    const auto external_branch = emit_arm64_block({branch}, 0x3000);
    assert(external_branch.find(".globl nr360_guest_00003008\n") != std::string::npos);
    assert(external_branch.find("b nr360_guest_00003008\n") != std::string::npos);

    bc.branch_target = 0x40;
    const auto external_bc = emit_arm64_block({bc}, 0x4000);
    assert(external_bc.find(".globl nr360_guest_00004040\n") != std::string::npos);
    assert(external_bc.find("b nr360_guest_00004040\n") != std::string::npos);

    Instruction lbz{};
    lbz.op = Op::LoadByteZero;
    lbz.rt = 5; lbz.ra = 6; lbz.immediate = 3;
    const auto lbz_asm = emit_arm64(lbz);
    assert(lbz_asm.find("ldrb w11, [x22, w12, uxtw]") != std::string::npos);
    assert(lbz_asm.find("rev") == std::string::npos);

    Instruction lha{}; lha.op = Op::LoadHalfwordAlgebraic; lha.rt = 5; lha.ra = 6; lha.immediate = 2;
    const auto lha_asm = emit_arm64(lha);
    assert(lha_asm.find("rev16 w11, w11\n    sxth w11, w11\n") != std::string::npos);

    Instruction lhz{};
    lhz.op = Op::LoadHalfwordZero;
    lhz.rt = 5; lhz.ra = 6; lhz.immediate = 2;
    const auto lhz_asm = emit_arm64(lhz);
    assert(lhz_asm.find("ldrh w11, [x22, w12, uxtw]") != std::string::npos);
    assert(lhz_asm.find("rev16 w11, w11") != std::string::npos);

    Instruction stb{};
    stb.op = Op::StoreByte;
    stb.rt = 5; stb.ra = 6; stb.immediate = 1;
    const auto stb_asm = emit_arm64(stb);
    assert(stb_asm.find("strb w11, [x22, w12, uxtw]") != std::string::npos);
    assert(stb_asm.find("rev") == std::string::npos);

    Instruction sth{};
    sth.op = Op::StoreHalfword;
    sth.rt = 5; sth.ra = 6; sth.immediate = 2;
    const auto sth_asm = emit_arm64(sth);
    assert(sth_asm.find("rev16 w11, w11") != std::string::npos);
    assert(sth_asm.find("strh w11, [x22, w12, uxtw]") != std::string::npos);

    std::vector<std::uint8_t> xex(32, 0);
    xex[0] = 'X'; xex[1] = 'E'; xex[2] = 'X'; xex[3] = '2';
    xex[4] = 0x12; xex[7] = 0x34;
    xex[20] = 0; xex[21] = 0; xex[22] = 0; xex[23] = 1;
    xex[24] = 0x10; xex[25] = 0; xex[26] = 0; xex[27] = 1;
    xex[28] = 0; xex[29] = 0; xex[30] = 0; xex[31] = 0x80;
    const auto header = parse_xex2_header(xex);
    assert(header.module_flags == 0x12000034u);
    assert(header.optional_headers.size() == 1);
    assert(header.optional_headers[0].key == 0x10000001u);
    assert(header.optional_headers[0].value == 0x80u);

    bool bad_magic = false;
    try { (void)parse_xex2_header(std::vector<std::uint8_t>(24, 0)); }
    catch (const std::runtime_error&) { bad_magic = true; }
    assert(bad_magic);

    // Export representative emitter output so CI can assemble the real output
    // with an AArch64 assembler, rather than checking strings alone.
    std::ofstream assembly("arm64_backend_validation.s");
    assert(assembly.good());
    assembly << ".text\n.global nr360_backend_validation\nnr360_backend_validation:\n";
    std::vector<Instruction> validation_block{
        addi, subfic, addic, addic_record, mulli, rotate, insert, cmpwi, cmplwi, andi, andis,
        add_record, addze, addze_record, addme, addme_record, mflr, mtlr, mfctr, mtctr, lbzx, lhzx, lhax, lwzx, stbx, sthx, stwx, lha, nor,
        lwz, stw, lbz, lhz, stb, sth, branch, bc
    };
    assembly << emit_arm64_block(validation_block, 0x8000);
    assembly << "    ret\n";
    assert(assembly.good());
}
