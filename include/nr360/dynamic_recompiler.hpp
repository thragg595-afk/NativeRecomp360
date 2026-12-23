#pragma once

#include "nr360/cpu.hpp"

#include <cstddef>
#include <cstdint>
#include <memory>
#include <mutex>
#include <unordered_map>
#include <vector>

namespace nr360 {

// Runtime block cache for the currently supported PPC-to-AArch64 subset.
// The generated entry receives CpuState::gpr in x0 and CpuState* in x1.
class DynamicRecompiler {
public:
    explicit DynamicRecompiler(std::size_t max_block_bytes = 64 * 1024);
    ~DynamicRecompiler();

    DynamicRecompiler(const DynamicRecompiler&) = delete;
    DynamicRecompiler& operator=(const DynamicRecompiler&) = delete;

    // Executes a cached or newly compiled block on native AArch64 hosts.
    // On other architectures, throws std::runtime_error.
    void execute_block(CpuState& state,
                       std::uint32_t guest_start_address,
                       const std::vector<std::uint32_t>& ppc_words);
    void execute_block(CpuState& state, GuestMemory& memory,
                       std::uint32_t guest_start_address,
                       const std::vector<std::uint32_t>& ppc_words);

    void clear_cache();
    std::size_t cached_blocks() const;
    static bool host_can_execute() noexcept;

private:
    struct Block;
    void execute_block_impl(CpuState& state, GuestMemory* memory,
                            std::uint32_t guest_start_address,
                            const std::vector<std::uint32_t>& ppc_words);
    std::size_t max_block_bytes_;
    mutable std::mutex mutex_;
    std::unordered_map<std::uint32_t, std::unique_ptr<Block>> blocks_;
};

} // namespace nr360
