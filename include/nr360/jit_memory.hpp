#pragma once

#include <cstddef>
#include <cstdint>
#include <vector>

namespace nr360 {

// Owns a page-aligned region for a future native-code JIT backend.
// Writing is allowed before seal(); after sealing, the region is executable
// and no longer writable through this API.
class JitMemory {
public:
    explicit JitMemory(std::size_t capacity);
    ~JitMemory();

    JitMemory(const JitMemory&) = delete;
    JitMemory& operator=(const JitMemory&) = delete;
    JitMemory(JitMemory&& other) noexcept;
    JitMemory& operator=(JitMemory&& other) noexcept;

    void write(std::size_t offset, const std::vector<std::uint8_t>& code);
    void seal();
    bool sealed() const noexcept { return sealed_; }
    std::size_t capacity() const noexcept { return capacity_; }
    const void* address() const noexcept { return memory_; }

private:
    void release() noexcept;
    void* memory_{};
    std::size_t capacity_{};
    std::size_t mapped_size_{};
    bool sealed_{};
};

} // namespace nr360
