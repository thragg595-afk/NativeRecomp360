#include "nr360/ppc_decoder.hpp"

#include <cassert>
#include <cstdint>

int main() {
    // addi r3, r0, 1
    const auto addi = nr360::decode_ppc(0x38600001u);
    assert(addi.op == nr360::Op::AddImmediate);
    assert(addi.rt == 3 && addi.ra == 0 && addi.immediate == 1);

    // ori r4, r3, 0x1234
    const auto ori = nr360::decode_ppc(0x60641234u);
    assert(ori.op == nr360::Op::OrImmediate);
    assert(ori.rt == 3 && ori.ra == 4 && static_cast<std::uint16_t>(ori.immediate) == 0x1234);

    const auto unsupported = nr360::decode_ppc(0xffffffffu);
    assert(unsupported.op == nr360::Op::Unsupported);
}
