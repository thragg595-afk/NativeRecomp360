#include "nr360/guest_memory.hpp"

#include <limits>
#include <stdexcept>
#include <utility>

namespace nr360 {
namespace {
constexpr std::uint64_t guest_space_size = std::uint64_t{1} << 32;
}

GuestMemory GuestMemory::create_xbox360(std::size_t requested_size, std::uint32_t guest_base) {
    if (requested_size == 0 || requested_size > xbox360_ram_capacity)
        throw std::invalid_argument("Xbox 360 guest RAM must be between 1 byte and 512 MiB");
    return GuestMemory(requested_size, guest_base);
}

GuestMemory::GuestMemory(std::size_t size, std::uint32_t guest_base)
    : bytes_(size, 0), guest_base_(guest_base) {
    if (static_cast<std::uint64_t>(size) > guest_space_size - guest_base_)
        throw std::invalid_argument("guest memory range exceeds the 32-bit address space");
}

GuestMemory::GuestMemory(std::vector<std::uint8_t> bytes, std::uint32_t guest_base)
    : bytes_(std::move(bytes)), guest_base_(guest_base) {
    if (static_cast<std::uint64_t>(bytes_.size()) > guest_space_size - guest_base_)
        throw std::invalid_argument("guest memory range exceeds the 32-bit address space");
}

std::size_t GuestMemory::checked_offset(std::uint32_t address, std::size_t count) const {
    if (address < guest_base_)
        throw std::out_of_range("guest address is below the mapped memory range");
    const auto offset = static_cast<std::uint64_t>(address) - guest_base_;
    if (offset > bytes_.size() || count > bytes_.size() - static_cast<std::size_t>(offset))
        throw std::out_of_range("guest memory access is outside the mapped range");
    return static_cast<std::size_t>(offset);
}

std::uint8_t GuestMemory::read8(std::uint32_t address) const {
    return bytes_[checked_offset(address, 1)];
}

std::uint16_t GuestMemory::read16(std::uint32_t address) const {
    if ((address & 1u) != 0)
        throw std::out_of_range("guest halfword read is unaligned");
    const auto p = checked_offset(address, 2);
    return static_cast<std::uint16_t>((std::uint16_t(bytes_[p]) << 8) |
                                      std::uint16_t(bytes_[p + 1]));
}

std::uint32_t GuestMemory::read32(std::uint32_t address) const {
    if ((address & 3u) != 0)
        throw std::out_of_range("guest word read is unaligned");
    const auto p = checked_offset(address, 4);
    return (std::uint32_t(bytes_[p]) << 24) |
           (std::uint32_t(bytes_[p + 1]) << 16) |
           (std::uint32_t(bytes_[p + 2]) << 8) |
            std::uint32_t(bytes_[p + 3]);
}

void GuestMemory::write8(std::uint32_t address, std::uint8_t value) {
    bytes_[checked_offset(address, 1)] = value;
}

void GuestMemory::write16(std::uint32_t address, std::uint16_t value) {
    if ((address & 1u) != 0)
        throw std::out_of_range("guest halfword write is unaligned");
    const auto p = checked_offset(address, 2);
    bytes_[p] = static_cast<std::uint8_t>(value >> 8);
    bytes_[p + 1] = static_cast<std::uint8_t>(value);
}

void GuestMemory::write32(std::uint32_t address, std::uint32_t value) {
    if ((address & 3u) != 0)
        throw std::out_of_range("guest word write is unaligned");
    const auto p = checked_offset(address, 4);
    bytes_[p] = static_cast<std::uint8_t>(value >> 24);
    bytes_[p + 1] = static_cast<std::uint8_t>(value >> 16);
    bytes_[p + 2] = static_cast<std::uint8_t>(value >> 8);
    bytes_[p + 3] = static_cast<std::uint8_t>(value);
}

std::vector<std::uint8_t> GuestMemory::read_bytes(std::uint32_t address, std::size_t count) const {
    const auto p = checked_offset(address, count);
    return {bytes_.begin() + static_cast<std::ptrdiff_t>(p),
            bytes_.begin() + static_cast<std::ptrdiff_t>(p + count)};
}

void GuestMemory::write_bytes(std::uint32_t address, const std::vector<std::uint8_t>& bytes) {
    const auto p = checked_offset(address, bytes.size());
    for (std::size_t i = 0; i < bytes.size(); ++i)
        bytes_[p + i] = bytes[i];
}

} // namespace nr360
