// equivalence_tests.cpp — сверка src/fast.hpp с последовательной эмуляцией пересчёта игры
// (src/emulate.hpp) на случайных галактиках. Игра не нужна.
//
//   zig c++ -target x86_64-windows-gnu -std=c++17 -O2 -static tests/equivalence_tests.cpp -o build/equivalence_tests.exe
//
// 1. стоимости линий > 0: результат обязан совпасть с эмуляцией побайтно, при любом числе потоков;
// 2. есть линии стоимости 0: либо результат совпадает, либо плагин отказывается в пользу игры
//    (A* игры вернул не кратчайший путь). Молча разойтись с игрой он не вправе.

#include "../src/fast.hpp"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <set>
#include <utility>
#include <vector>

namespace {

struct Rng {
    std::uint64_t s;
    std::uint64_t next() {
        s ^= s << 13;
        s ^= s >> 7;
        s ^= s << 17;
        return s;
    }
    double uniform() { return static_cast<double>(next() >> 11) * (1.0 / 9007199254740992.0); }
};

// Как появляются линии стоимости 0.
enum class ZeroLanes { none, short_edges, colocated };

// Системы на плоскости, каждая соединена с двумя-тремя ближайшими; стоимость линии — как у игры
// при цене 100000 за единицу расстояния (оценка по прямой в 140a5b0f0 — 90000 за единицу).
pathemu::Graph make_galaxy(Rng& rng, int n, double side, ZeroLanes zero) {
    pathemu::Graph gr;
    gr.n = n;
    gr.px.resize(n);
    gr.py.resize(n);
    std::vector<double> x(n), y(n);
    for (int i = 0; i < n; ++i) {
        x[i] = rng.uniform() * side;
        y[i] = rng.uniform() * side;
        // часть систем стоит в той же точке, что и предыдущая
        if (zero == ZeroLanes::colocated && i > 0 && rng.next() % 7 == 0) {
            const int j = static_cast<int>(rng.next() % static_cast<std::uint64_t>(i));
            x[i] = x[j];
            y[i] = y[j];
        }
        gr.px[i] = static_cast<std::int64_t>(x[i] * 100000.0);
        gr.py[i] = static_cast<std::int64_t>(y[i] * 100000.0);
    }
    gr.adj.assign(n, {});
    std::set<std::pair<int, int>> edges;
    for (int i = 0; i < n; ++i) {
        const int wanted = 2 + static_cast<int>(rng.next() % 2);
        std::vector<std::pair<double, int>> by_distance;
        for (int j = 0; j < n; ++j)
            if (j != i) by_distance.push_back({std::hypot(x[i] - x[j], y[i] - y[j]), j});
        std::sort(by_distance.begin(), by_distance.end());
        for (int k = 0; k < wanted && k < static_cast<int>(by_distance.size()); ++k)
            edges.insert({std::min(i, by_distance[k].second), std::max(i, by_distance[k].second)});
    }
    for (const auto& [a, b] : edges) {
        const double d = std::hypot(x[a] - x[b], y[a] - y[b]);
        std::int64_t cost = static_cast<std::int64_t>(d * 100000.0);
        if (zero == ZeroLanes::short_edges && cost < 100000) cost = 0;
        gr.adj[a].push_back({b, cost});
        gr.adj[b].push_back({a, cost});
    }
    gr.has_lanes.assign(n, 0);
    for (int i = 0; i < n; ++i) gr.has_lanes[i] = gr.adj[i].empty() ? 0 : 1;
    return gr;
}

struct Outcome {
    bool same = true;
    bool fallback = false;  // плагин отказался бы: A* игры вернул не кратчайший путь
};

Outcome compare(const pathemu::Graph& gr, int threads) {
    pathemu::Matrix game, ours;
    pathemu::rebuild_serial(gr, game);
    pathfast::Stats st;
    pathfast::rebuild(gr, ours, threads, st);
    Outcome out;
    out.fallback = st.astar_not_shortest != 0;
    out.same = game.dist == ours.dist && game.hops == ours.hops;
    return out;
}

int run(const char* title, ZeroLanes zero, int graphs) {
    Rng rng{0x9e3779b97f4a7c15ull ^ static_cast<std::uint64_t>(graphs) ^ static_cast<std::uint64_t>(zero)};
    int same = 0, fallback = 0, threads_differ = 0;
    std::int64_t seed_of_first_failure = -1;
    for (int g = 0; g < graphs; ++g) {
        const std::uint64_t seed = rng.s;
        const int n = 12 + static_cast<int>(rng.next() % 40);
        const pathemu::Graph gr = make_galaxy(rng, n, 4.0 + rng.uniform() * 30.0, zero);
        const Outcome one = compare(gr, 1);
        const Outcome many = compare(gr, 4);
        // с нулевыми линиями откат к игре — допустимый исход
        const bool ok = one.same || (zero != ZeroLanes::none && one.fallback);
        const bool differs_with_threads = one.same != many.same || one.fallback != many.fallback;
        same += one.same;
        fallback += one.fallback;
        threads_differ += differs_with_threads;
        if (ok && !differs_with_threads) continue;
        if (seed_of_first_failure < 0) seed_of_first_failure = static_cast<std::int64_t>(seed);
        if (threads_differ + (graphs - same - fallback) < 6)
            std::printf("  galaxy %d (rng seed %llx): identical %d, fallback %d; with 4 threads: identical %d, "
                        "fallback %d\n",
                        g, static_cast<unsigned long long>(seed), one.same ? 1 : 0, one.fallback ? 1 : 0,
                        many.same ? 1 : 0, many.fallback ? 1 : 0);
    }
    std::printf("%s: galaxies %d, identical %d, plugin falls back %d, threads 1 vs 4 differ %d\n",
                title, graphs, same, fallback, threads_differ);
    if (seed_of_first_failure >= 0) {
        std::printf("  FAILED: first failing galaxy has rng seed %llx\n",
                    static_cast<unsigned long long>(seed_of_first_failure));
        return 1;
    }
    return 0;
}

}  // namespace

int main() {
    if (run("positive lane costs", ZeroLanes::none, 3000) != 0) return 1;
    if (run("zero-cost lanes: short edges", ZeroLanes::short_edges, 3000) != 0) return 1;
    if (run("zero-cost lanes: colocated systems", ZeroLanes::colocated, 3000) != 0) return 1;
    return 0;
}
