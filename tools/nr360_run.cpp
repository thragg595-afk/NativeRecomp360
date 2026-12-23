#include "nr360/ppc_machine.hpp"

#include <charconv>
#include <cstdint>
#include <fstream>
#include <iostream>
#include <iterator>
#include <stdexcept>
#include <string>
#include <vector>

namespace {
std::uint32_t parse_u32(const char* value, const char* label) {
    std::uint32_t result{};
    const std::string text(value);
    const auto* begin = text.data();
    const auto* end = begin + text.size();
    const auto parsed = std::from_chars(begin, end, result, 10);
    if (parsed.ec != std::errc{} || parsed.ptr != end)
        throw std::runtime_error(std::string("invalid ") + label);
    return result;
}

std::size_t parse_size(const char* value) {
    std::size_t result{};
    const std::string text(value);
    const auto parsed = std::from_chars(text.data(), text.data() + text.size(), result);
    if (parsed.ec != std::errc{} || parsed.ptr != text.data() + text.size() || result == 0)
        throw std::runtime_error("invalid instruction budget");
    return result;
}
}

int main(int argc, char** argv) {
    try {
        if (argc != 5) {
            std::cerr << "Usage: nr360-run <raw-ppc-big-endian.bin> <guest-base-decimal> <entry-decimal> <instruction-budget-decimal>\n";
            return 2;
        }
        std::ifstream input(argv[1], std::ios::binary);
        if (!input) throw std::runtime_error("cannot open PowerPC image");
        const std::vector<std::uint8_t> bytes{
            std::istreambuf_iterator<char>(input), std::istreambuf_iterator<char>()};
        if (bytes.empty() || (bytes.size() & 3u) != 0)
            throw std::runtime_error("raw PowerPC image must contain complete 4-byte instructions");

        const auto base = parse_u32(argv[2], "guest base address");
        const auto entry = parse_u32(argv[3], "entry address");
        const auto budget = parse_size(argv[4]);
        nr360::GuestMemory memory(bytes, base);
        nr360::CpuState state{};
        state.pc = entry;
        nr360::PpcMachine machine(memory);
        const auto result = machine.run(state, budget, 0xffffffffu);

        std::cout << "Executed instructions: " << result.instructions_executed << "\n"
                  << "PC: 0x" << std::hex << state.pc << std::dec << "\n";
        for (std::size_t i = 0; i < state.gpr.size(); ++i)
            std::cout << "r" << i << "=0x" << std::hex << state.gpr[i]
                      << ((i % 4 == 3) ? "\n" : "  ");
        std::cout << std::dec;
        return 0;
    } catch (const std::exception& error) {
        std::cerr << "Execution error: " << error.what() << "\n";
        return 1;
    }
}
