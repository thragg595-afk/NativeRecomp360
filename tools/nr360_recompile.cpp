#include "nr360/ppc_to_arm64.hpp"

#include <cstdint>
#include <cstdlib>
#include <fstream>
#include <iostream>
#include <stdexcept>
#include <string>
#include <vector>

int main(int argc, char** argv) {
    if (argc < 4) {
        std::cerr << "Usage: nr360-recompile <guest-start-hex> <output.bin> <ppc-word-hex> [word ...]\n";
        return 2;
    }

    try {
        char* end = nullptr;
        const auto start = std::strtoul(argv[1], &end, 16);
        if (end == argv[1] || *end != '\0' || start > 0xfffffffful)
            throw std::invalid_argument("invalid 32-bit guest start address");

        std::vector<std::uint32_t> words;
        for (int i = 3; i < argc; ++i) {
            end = nullptr;
            const auto value = std::strtoul(argv[i], &end, 16);
            if (end == argv[i] || *end != '\0' || value > 0xfffffffful)
                throw std::invalid_argument("invalid 32-bit PowerPC instruction word");
            words.push_back(static_cast<std::uint32_t>(value));
        }

        const nr360::PpcToArm64 compiler;
        const auto code = compiler.compile_block(words, static_cast<std::uint32_t>(start));
        std::ofstream output(argv[2], std::ios::binary | std::ios::trunc);
        if (!output) throw std::runtime_error("cannot open output file");
        if (!code.empty())
            output.write(reinterpret_cast<const char*>(code.data()),
                         static_cast<std::streamsize>(code.size()));
        if (!output) throw std::runtime_error("failed writing ARM64 output");
        std::cout << "Wrote " << code.size() << " bytes of AArch64 machine code to "
                  << argv[2] << "\n";
        return 0;
    } catch (const std::exception& error) {
        std::cerr << "Compilation failed: " << error.what() << "\n";
        return 1;
    }
}
