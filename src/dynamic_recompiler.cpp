#include "nr360/dynamic_recompiler.hpp"

#include "nr360/jit_memory.hpp"
#include "nr360/jit_memory_helpers.hpp"
#include "nr360/guest_memory.hpp"
#include "nr360/ppc_decoder.hpp"
#include "nr360/ppc_to_arm64.hpp"

#include <algorithm>
#include <cstring>
#include <stdexcept>
#include <utility>

namespace nr360 {
namespace {

// x19 points to CpuState::gpr; x20 points to the complete CpuState.
constexpr std::uint32_t prologue[] = {
    0xa9bf5bf5u, // stp x21, x22, [sp, #-16]!
    0xa9be53f3u, // stp x19, x20, [sp, #-32]!
    0xa9017bfdu, // stp x29, x30, [sp, #16]
    0xaa0003f3u, // mov x19, x0
    0xaa0103f4u, // mov x20, x1
    0xaa0203f5u  // mov x21, x2 (GuestMemory*)
};
constexpr std::uint32_t epilogue[] = {
    0xa9417bfdu, // ldp x29, x30, [sp, #16]
    0xa8c253f3u, // ldp x19, x20, [sp], #32
    0xa8c15bf5u, // ldp x21, x22, [sp], #16
    0xd65f03c0u  // ret
};

void append_word(std::vector<std::uint8_t>& bytes, std::uint32_t word) {
    bytes.push_back(static_cast<std::uint8_t>(word));
    bytes.push_back(static_cast<std::uint8_t>(word >> 8));
    bytes.push_back(static_cast<std::uint8_t>(word >> 16));
    bytes.push_back(static_cast<std::uint8_t>(word >> 24));
}

std::vector<std::uint8_t> make_callable_block(
    const std::vector<std::uint32_t>& ppc_words,
    std::uint32_t guest_start_address) {
    PpcToArm64 translator;
    const auto body = translator.compile_block(ppc_words, guest_start_address);
    std::vector<std::uint8_t> code;
    code.reserve(sizeof(prologue) + body.size() + sizeof(epilogue));
    for (const auto word : prologue) append_word(code, word);
    code.insert(code.end(), body.begin(), body.end());
    for (const auto word : epilogue) append_word(code, word);
    return code;
}

using EntryPoint = void (*)(std::uint32_t*, CpuState*, GuestMemory*);

} // namespace

struct DynamicRecompiler::Block {
    explicit Block(std::size_t capacity) : memory(capacity) {}

    std::vector<std::uint32_t> source;
    bool force_branch_exit{};
    JitMemory memory;
    EntryPoint entry{};
};

DynamicRecompiler::DynamicRecompiler(std::size_t max_block_bytes)
    : max_block_bytes_(max_block_bytes) {
    if (max_block_bytes_ < 16)
        throw std::invalid_argument("dynamic recompiler block capacity is too small");
}

DynamicRecompiler::~DynamicRecompiler() = default;

bool DynamicRecompiler::host_can_execute() noexcept {
#if defined(__aarch64__) || defined(_M_ARM64)
    return true;
#else
    return false;
#endif
}

void DynamicRecompiler::execute_block(
    CpuState& state,
    std::uint32_t guest_start_address,
    const std::vector<std::uint32_t>& ppc_words) {
    execute_block_impl(state, nullptr, guest_start_address, ppc_words, false);
}

void DynamicRecompiler::execute_block(
    CpuState& state, GuestMemory& memory,
    std::uint32_t guest_start_address,
    const std::vector<std::uint32_t>& ppc_words) {
    execute_block_impl(state, &memory, guest_start_address, ppc_words, false);
}

void DynamicRecompiler::execute_block_impl(
    CpuState& state, GuestMemory* memory,
    std::uint32_t guest_start_address,
    const std::vector<std::uint32_t>& ppc_words,
    bool force_branch_exit) {
    if (!host_can_execute())
        throw std::runtime_error("dynamic PowerPC recompilation execution requires an AArch64 host");
    if (ppc_words.empty())
        throw std::invalid_argument("cannot execute an empty PowerPC block");

    std::lock_guard<std::mutex> lock(mutex_);
    auto found = blocks_.find(guest_start_address);
    if (found == blocks_.end() || found->second->source != ppc_words ||
        found->second->force_branch_exit != force_branch_exit) {
        PpcToArm64 translator;
        const auto body = translator.compile_block(ppc_words, guest_start_address,
                                                    force_branch_exit);
        std::vector<std::uint8_t> code;
        code.reserve(sizeof(prologue) + body.size() + sizeof(epilogue));
        for (const auto word : prologue) append_word(code, word);
        code.insert(code.end(), body.begin(), body.end());
        for (const auto word : epilogue) append_word(code, word);
        if (code.size() > max_block_bytes_)
            throw std::length_error("translated block exceeds dynamic recompiler capacity");

        auto block = std::make_unique<Block>(max_block_bytes_);
        block->source = ppc_words;
        block->force_branch_exit = force_branch_exit;
        block->memory.write(0, code);
        block->memory.seal();
        block->entry = reinterpret_cast<EntryPoint>(
            const_cast<void*>(block->memory.address()));
        found = blocks_.insert_or_assign(guest_start_address, std::move(block)).first;
    }

    clear_jit_memory_fault();
    found->second->entry(state.gpr.data(), &state, memory);
    rethrow_jit_memory_fault();
}


std::size_t DynamicRecompiler::run(
    CpuState& state, GuestMemory& memory, std::size_t instruction_budget,
    std::optional<std::uint32_t> stop_pc) {
    if (!host_can_execute())
        throw std::runtime_error("dynamic PowerPC recompilation execution requires an AArch64 host");

    std::size_t executed = 0;
    while (executed < instruction_budget) {
        if (stop_pc && state.pc == *stop_pc) break;

        // Fetch exactly one instruction. This deliberately makes every branch
        // return to the dispatcher, so even a branch to itself consumes budget.
        const std::uint32_t instruction_pc = state.pc;
        const std::uint32_t word = memory.read32(instruction_pc);
        execute_block_impl(state, &memory, instruction_pc, {word}, true);
        ++executed;
    }
    return executed;
}

void DynamicRecompiler::clear_cache() {
    std::lock_guard<std::mutex> lock(mutex_);
    blocks_.clear();
}

std::size_t DynamicRecompiler::cached_blocks() const {
    std::lock_guard<std::mutex> lock(mutex_);
    return blocks_.size();
}

} // namespace nr360
