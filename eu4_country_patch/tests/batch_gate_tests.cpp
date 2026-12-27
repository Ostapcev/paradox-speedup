#include "batch_gate.hpp"
#include <atomic>
#include <thread>
#include <cstdlib>
#include <cstdio>

int main() {
    BatchGate gate;
    if (gate.enter() || !gate.drained()) return 1;
    gate.open();
    if (!gate.enter()) return 2;
    gate.close();
    if (gate.enter() || gate.drained()) return 3;
    gate.leave();
    if (!gate.drained()) return 4;

    std::atomic<bool> stop{false};
    std::atomic<unsigned> visits{0};
    std::atomic<unsigned> generation{0};
    std::thread workers[4];
    for (auto& worker : workers) {
        worker = std::thread([&] {
            while (!stop.load()) {
                if (!gate.enter()) { std::this_thread::yield(); continue; }
                unsigned before = generation;
                visits.fetch_add(1);
                std::this_thread::yield();
                if (generation != before || before == 0) std::abort();
                gate.leave();
            }
        });
    }
    for (unsigned i = 1; i <= 10000; ++i) {
        generation = i;
        const unsigned before = visits.load();
        gate.open();
        while (visits.load() == before) std::this_thread::yield();
        gate.close();
        while (!gate.drained()) std::this_thread::yield();
        generation = 0;
        if (gate.enter()) return 5;
    }
    stop.store(true);
    for (auto& worker : workers) worker.join();
    std::printf("10000 batches, %u worker visits\n", visits.load());
    return visits.load() ? 0 : 6;
}
