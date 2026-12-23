#include "nr360/ppc_decoder.hpp"

#include <cstdint>
#include <cstdlib>
#include <iostream>

int main(int argc, char** argv) {
    if (argc < 2) {
        std::cerr << "Usage: nr360 <PowerPC instruction word in hex> [word ...]\n";
        return 2;
    }
    for (int n = 1; n < argc; ++n) {
        char* end = nullptr;
        const auto value = std::strtoul(argv[n], &end, 16);
        if (end == argv[n] || *end != '\0' || value > 0xfffffffful) {
            std::cerr << "Invalid 32-bit hex word: " << argv[n] << '\n';
            return 2;
        }
        const auto decoded = nr360::decode_ppc(static_cast<std::uint32_t>(value));
        std::cout << nr360::describe(decoded) << '\n';
        if (decoded.op == nr360::Op::Unsupported) return 1;
    }
    return 0;
}
