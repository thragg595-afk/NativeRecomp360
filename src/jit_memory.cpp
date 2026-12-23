#include "nr360/jit_memory.hpp"

#include <cstring>
#include <stdexcept>
#include <utility>

#if defined(__unix__) || defined(__APPLE__)
#include <sys/mman.h>
#include <unistd.h>
#endif

#if defined(__APPLE__)
#include <TargetConditionals.h>
#include <libkern/OSCacheControl.h>
#include <pthread.h>
#endif

#if defined(__APPLE__) && defined(MAP_JIT) && TARGET_OS_IPHONE && defined(PTHREAD_JIT_WRITE_ALLOW_CALLBACKS_NP)
namespace {
struct JitWriteRequest {
    void* destination;
    const std::uint8_t* source;
    std::size_t size;
};

int nr360_jit_write_callback(void* opaque) {
    const auto* request = static_cast<const JitWriteRequest*>(opaque);
    if (!request || (!request->source && request->size != 0) ||
        (!request->destination && request->size != 0))
        return -1;
    std::memcpy(request->destination, request->source, request->size);
    return 0;
}
}
PTHREAD_JIT_WRITE_ALLOW_CALLBACKS_NP(nr360_jit_write_callback);
#endif

#if !defined(__unix__) && !defined(__APPLE__)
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
    int protection = PROT_READ | PROT_WRITE;
#if defined(__APPLE__) && defined(MAP_JIT)
    // MAP_JIT mappings must include executable permission; Apple enforces W^X
    // through its JIT write-protection mechanism.
    flags |= MAP_JIT;
    protection |= PROT_EXEC;
#endif
    memory_ = mmap(nullptr, mapped_size_, protection, flags, -1, 0);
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
    if (!memory_) throw std::logic_error("JIT memory is not allocated");
    if (sealed_) throw std::logic_error("JIT memory is already sealed");
    if (offset > capacity_ || code.size() > capacity_ - offset)
        throw std::out_of_range("JIT code exceeds allocated capacity");
    auto* destination = static_cast<std::uint8_t*>(memory_) + offset;
#if defined(__APPLE__) && defined(MAP_JIT) && TARGET_OS_IPHONE
#if defined(PTHREAD_JIT_WRITE_ALLOW_CALLBACKS_NP)
    JitWriteRequest request{destination, code.data(), code.size()};
    if (pthread_jit_write_with_callback_np(nr360_jit_write_callback, &request) != 0)
        throw std::runtime_error("Apple rejected the JIT write callback");
#else
    (void)destination;
    throw std::runtime_error("this Apple SDK does not expose the iOS JIT write callback API");
#endif
#elif defined(__APPLE__) && defined(MAP_JIT) && TARGET_OS_OSX
    pthread_jit_write_protect_np(0);
    std::memcpy(destination, code.data(), code.size());
    pthread_jit_write_protect_np(1);
#else
    std::memcpy(destination, code.data(), code.size());
#endif
}

void JitMemory::seal() {
    if (!memory_) throw std::logic_error("JIT memory is not allocated");
    if (sealed_) return;
#if defined(__APPLE__) && defined(MAP_JIT) && TARGET_OS_IPHONE
    // The iOS callback API restores executable protection after each write.
#elif defined(__APPLE__) && defined(MAP_JIT) && TARGET_OS_OSX
    pthread_jit_write_protect_np(1);
#else
    if (mprotect(memory_, mapped_size_, PROT_READ | PROT_EXEC) != 0)
        throw std::runtime_error("cannot mark JIT memory executable; platform policy may prohibit it");
#endif
#if defined(__APPLE__)
    sys_icache_invalidate(memory_, mapped_size_);
#else
    __builtin___clear_cache(static_cast<char*>(memory_),
                            static_cast<char*>(memory_) + mapped_size_);
#endif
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
