#pragma once

#include <atomic>
#include <condition_variable>
#include <cstddef>
#include <cstdint>
#include <mutex>
#include <thread>
#include <vector>

namespace knowledgepatch {

// The snapshot has a fixed (signed 32-bit) country count. Claim small
// ranges to avoid bouncing the shared counter between cores for every tag.
constexpr std::size_t country_batch(std::size_t previous_pairs) noexcept {
    return previous_pairs >= 550 ? 64 : 2;
}

template<class Visit>
void visit_countries(std::atomic<std::size_t>& next, std::size_t count, std::size_t previous_pairs, Visit visit) {
    const auto batch = country_batch(previous_pairs);
    if (batch == 2) {
        // Pair opposite halves to spread expensive province scans across workers.
        const auto half = (count + 1) / 2;
        for (;;) {
            const auto index = next.fetch_add(1, std::memory_order_relaxed);
            if (index >= half) return;
            visit(index);
            if (index + half < count) visit(index + half);
        }
    }
    for (;;) {
        const auto first = next.fetch_add(batch, std::memory_order_relaxed);
        if (first >= count) return;
        const auto end = first + batch < count ? first + batch : count;
        for (auto index = first; index < end; ++index) visit(index);
    }
}

class ParallelPool {
public:
    using Job = void (*)(void* context, std::size_t worker_index) noexcept;

    ~ParallelPool() { stop(); }
    bool start(std::size_t total_workers);
    void run(Job job, void* context);
    void stop() noexcept;
    std::size_t size() const noexcept { return total_workers_; }

private:
    void worker(std::size_t index) noexcept;

    std::vector<std::thread> threads_;
    std::mutex mutex_;
    std::mutex run_mutex_;
    std::condition_variable work_available_;
    std::condition_variable work_done_;
    Job job_ = nullptr;
    void* context_ = nullptr;
    std::uint64_t generation_ = 0;
    std::size_t remaining_ = 0;
    std::size_t total_workers_ = 0;
    bool stopping_ = false;
};

}  // namespace knowledgepatch
