// Global allocation counter used by the real-time safety tests.
//
// Overriding operator new/delete in the test binary lets a test assert that a
// code path performed zero heap allocations, which is the audio-thread rule the
// blueprint states as non-negotiable. Counting is off by default and only
// enabled around the code under test, so the harness itself is unaffected.
#include <atomic>
#include <cstdlib>
#include <new>

namespace genesis_test {

std::atomic<bool> g_counting{false};
std::atomic<long long> g_allocations{0};
std::atomic<long long> g_frees{0};

void start_counting() {
    g_allocations.store(0);
    g_frees.store(0);
    g_counting.store(true);
}

void stop_counting() { g_counting.store(false); }

long long allocation_count() { return g_allocations.load(); }

}  // namespace genesis_test

void* operator new(std::size_t size) {
    if (genesis_test::g_counting.load(std::memory_order_relaxed)) {
        genesis_test::g_allocations.fetch_add(1, std::memory_order_relaxed);
    }
    void* pointer = std::malloc(size == 0 ? 1 : size);
    if (pointer == nullptr) {
        throw std::bad_alloc();
    }
    return pointer;
}

void* operator new[](std::size_t size) { return ::operator new(size); }

void* operator new(std::size_t size, const std::nothrow_t&) noexcept {
    if (genesis_test::g_counting.load(std::memory_order_relaxed)) {
        genesis_test::g_allocations.fetch_add(1, std::memory_order_relaxed);
    }
    return std::malloc(size == 0 ? 1 : size);
}

void* operator new[](std::size_t size, const std::nothrow_t& tag) noexcept {
    return ::operator new(size, tag);
}

void operator delete(void* pointer) noexcept {
    if (pointer != nullptr) {
        if (genesis_test::g_counting.load(std::memory_order_relaxed)) {
            genesis_test::g_frees.fetch_add(1, std::memory_order_relaxed);
        }
        std::free(pointer);
    }
}

void operator delete[](void* pointer) noexcept { ::operator delete(pointer); }

void operator delete(void* pointer, std::size_t) noexcept { ::operator delete(pointer); }

void operator delete[](void* pointer, std::size_t) noexcept { ::operator delete(pointer); }

void operator delete(void* pointer, const std::nothrow_t&) noexcept { ::operator delete(pointer); }

void operator delete[](void* pointer, const std::nothrow_t&) noexcept { ::operator delete(pointer); }
