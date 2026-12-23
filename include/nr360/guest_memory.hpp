#pragma once

#include <cstddef>
#include <cstdint>
#include <vector>

namespace nr360 {

// Bounded, big-endian byte-addressable memory for a 32-bit guest address space.
class GuestMemory {
public:
    static constexpr std::size_t xbox360_ram_capacity = 512ull * 1024ull * 1024ull;
    static GuestMemory create_xbox360(std::size_t requested_size = xbox360_ram_capacity,
                                      std::uint32_t guest_base = 0);

    explicit GuestMemory(std::size_t size, std::uint32_t guest_base = 0);
    explicit GuestMemory(std::vector<std::uint8_t> bytes, std::uint32_t guest_base = 0);

    std::uint8_t read8(std::uint32_t address) const;
    std::uint16_t read16(std::uint32_t address) const;
    std::uint32_t read32(std::uint32_t address) const;

    void write8(std::uint32_t address, std::uint8_t value);
    void write16(std::uint32_t address, std::uint16_t value);
    void write32(std::uint32_t address, std::uint32_t value);

    std::vector<std::uint8_t> read_bytes(std::uint32_t address, std::size_t count) const;
    void write_bytes(std::uint32_t address, const std::vector<std::uint8_t>& bytes);

    std::uint32_t guest_base() const noexcept { return guest_base_; }
    std::size_t size() const noexcept { return bytes_.size(); }
    const std::vector<std::uint8_t>& bytes() const noexcept { return bytes_; }

private:
    std::size_t checked_offset(std::uint32_t address, std::size_t count) const;

    std::vector<std::uint8_t> bytes_;
    std::uint32_t guest_base_{};
};

} // namespace nr360
