#include "nr360/arm64_emitter.hpp"
#include "nr360/xex.hpp"

#include <cassert>
#include <stdexcept>
#include <string>
#include <vector>

int main() {
    using namespace nr360;

    Instruction add{};
    add.op = Op::Add;
    add.rt = 3; add.ra = 4; add.rb = 5;
    assert(emit_arm64(add) == "    add w3, w4, w5\n");

    Instruction unsupported{};
    unsupported.op = Op::LoadWordZero;
    bool rejected = false;
    try { (void)emit_arm64(unsupported); }
    catch (const std::runtime_error&) { rejected = true; }
    assert(rejected);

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
}
