#pragma once
#include <atomic>

// One dispatcher. Publish the job after preparing all inputs. A semaphore token
// is only a wake-up hint: even a delayed worker must join an open batch before
// reading job state. Closing and joining are ordered by the same atomic.
class BatchGate {
    static constexpr unsigned closed = 1u << 31;
    std::atomic<unsigned> state{closed};
public:
    void open() noexcept { state.store(0, std::memory_order_release); }
    bool enter() noexcept {
        unsigned value = state.load(std::memory_order_relaxed);
        while (!(value & closed)) {
            if (state.compare_exchange_weak(value, value + 1, std::memory_order_acquire,
                                            std::memory_order_relaxed)) return true;
        }
        return false;
    }
    void leave() noexcept { state.fetch_sub(1, std::memory_order_release); }
    void close() noexcept { state.fetch_or(closed, std::memory_order_acq_rel); }
    bool drained() const noexcept { return state.load(std::memory_order_acquire) == closed; }
};
