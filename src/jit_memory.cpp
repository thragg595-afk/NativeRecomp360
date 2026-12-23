#include "nr360/jit_memory.hpp"

#include <cstring>
#include <stdexcept>
#include <utility>

#if defined(__unix__) || defined(__APPLE__)
#include <sys/mman.h>
#include <unistd.h>
#if defined(__APPLE__) && defined(MAP_JIT)
#include <pthread.h>
#endif
#else
#error "JitMemory currently requires a POSIX memory-mapping platform"
#endif

namespace nr360 {
namespace {
std::size_t page_round_up(std::size_t value, std::size_t page) {
    if (value == 0 || value > static_cast<std::size_t>(-1) - (page - 1))
        throw std::invalid_argument("invalid JIT memory capacity");
    return ((value + page - 1) / page) * page;
}
}

JitMemory::JitMemory(std::size_t capacity) : capacity_(capacity) {
    const long page = sysconf(_SC_PAGESIZE);
    if (page <= 0) throw std::runtime_error("cannot determine system page size");
    mapped_size_ = page_round_up(capacity, static_cast<std::size_t>(page));
    int flags = MAP_PRIVATE | MAP_ANONYMOUS;
#if defined(__APPLE__) && defined(MAP_JIT)
    flags |= MAP_JIT;
#endif
    memory_ = mmap(nullptr, mapped_size_, PROT_READ | PROT_WRITE, flags, -1, 0);
    if (memory_ == MAP_FAILED) {
        memory_ = nullptr;
        throw std::runtime_error("cannot allocate JIT memory; platform policy may prohibit it");
    }
}

JitMemory::~JitMemory() { release(); }

JitMemory::JitMemory(JitMemory&& other) noexcept
    : memory_(std::exchange(other.memory_, nullptr)),
      capacity_(std::exchange(other.capacity_, 0)),
      mapped_size_(std::exchange(other.mapped_size_, 0)),
      sealed_(std::exchange(other.sealed_, false)) {}

JitMemory& JitMemory::operator=(JitMemory&& other) noexcept {
    if (this != &other) {
        release();
        memory_ = std::exchange(other.memory_, nullptr);
        capacity_ = std::exchange(other.capacity_, 0);
        mapped_size_ = std::exchange(other.mapped_size_, 0);
        sealed_ = std::exchange(other.sealed_, false);
    }
    return *this;
}

void JitMemory::write(std::size_t offset, const std::vector<std::uint8_t>& code) {
    if (sealed_) throw std::logic_error("JIT memory is already sealed");
    if (offset > capacity_ || code.size() > capacity_ - offset)
        throw std::out_of_range("JIT code exceeds allocated capacity");
#if defined(__APPLE__) && defined(MAP_JIT)
    // MAP_JIT regions use the per-thread write-protection switch on Apple platforms.
    pthread_jit_write_protect_np(0);
#endif
    std::memcpy(static_cast<std::uint8_t*>(memory_) + offset, code.data(), code.size());
#if defined(__APPLE__) && defined(MAP_JIT)
    pthread_jit_write_protect_np(1);
#endif
}

void JitMemory::seal() {
    if (sealed_) return;
#if defined(__APPLE__) && defined(MAP_JIT)
    pthread_jit_write_protect_np(1);
#else
    if (mprotect(memory_, mapped_size_, PROT_READ | PROT_EXEC) != 0)
        throw std::runtime_error("cannot mark JIT memory executable; platform policy may prohibit it");
#endif
    __builtin___clear_cache(static_cast<char*>(memory_),
                            static_cast<char*>(memory_) + mapped_size_);
    sealed_ = true;
}

void JitMemory::release() noexcept {
    if (memory_) munmap(memory_, mapped_size_);
    memory_ = nullptr;
    capacity_ = 0;
    mapped_size_ = 0;
    sealed_ = false;
}

} // namespace nr360
