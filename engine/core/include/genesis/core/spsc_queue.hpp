// Bounded lock-free single-producer/single-consumer queue.
//
// This is the transfer mechanism between a generation/UI thread and the
// real-time thread: the producer may allocate and block, the consumer (the
// audio callback) never allocates, never locks, and never waits. push() reports
// fullness instead of growing. T must be trivially copyable so the ring buffer
// needs no per-element construction.
#pragma once

#include <array>
#include <atomic>
#include <cstddef>
#include <type_traits>

namespace genesis {

template <typename T, std::size_t CapacityPow2>
class SpscQueue {
    static_assert(CapacityPow2 >= 2, "capacity must be at least 2");
    static_assert((CapacityPow2 & (CapacityPow2 - 1)) == 0, "capacity must be a power of two");
    static_assert(std::is_trivially_copyable_v<T>, "queue elements must be trivially copyable");

public:
    static constexpr std::size_t capacity() noexcept { return CapacityPow2; }

    // Producer side. Returns false when full; nothing is written.
    bool push(const T& value) noexcept {
        const std::size_t head = head_.load(std::memory_order_relaxed);
        const std::size_t next = (head + 1) & kMask;
        if (next == tail_.load(std::memory_order_acquire)) {
            return false;  // full
        }
        buffer_[head] = value;
        head_.store(next, std::memory_order_release);
        return true;
    }

    // Consumer side. Returns false when empty.
    bool pop(T& out) noexcept {
        const std::size_t tail = tail_.load(std::memory_order_relaxed);
        if (tail == head_.load(std::memory_order_acquire)) {
            return false;  // empty
        }
        out = buffer_[tail];
        tail_.store((tail + 1) & kMask, std::memory_order_release);
        return true;
    }

    // Approximate size; safe to call from either side, exact only when the
    // other side is idle.
    std::size_t size() const noexcept {
        const std::size_t head = head_.load(std::memory_order_acquire);
        const std::size_t tail = tail_.load(std::memory_order_acquire);
        return (head - tail) & kMask;
    }

    bool empty() const noexcept { return size() == 0; }

    // Producer side only, and only when the consumer is not running.
    void reset() noexcept {
        head_.store(0, std::memory_order_relaxed);
        tail_.store(0, std::memory_order_relaxed);
    }

private:
    static constexpr std::size_t kMask = CapacityPow2 - 1;

    std::array<T, CapacityPow2> buffer_{};
    alignas(64) std::atomic<std::size_t> head_{0};  // written by producer
    alignas(64) std::atomic<std::size_t> tail_{0};  // written by consumer
};

}  // namespace genesis
