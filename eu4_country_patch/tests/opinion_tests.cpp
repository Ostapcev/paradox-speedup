#include "opinion.hpp"
#include <cstdlib>
#include <cstdio>
#include <initializer_list>

static int calls;
static void visit(void*, int* index) {
    if (*index != calls++) std::abort();
    *index = -1;
}

int main() {
    struct { char pad[32]; int mode; } context{{}, 2};
    struct { char pad[16]; opinion::Task task; } table{{}, visit};
    void* impl = &table;
    struct Fn { char pad[56]; void* value; } fn{{}, &impl}, done{};
    auto run = [&](int start, int end) {
        return opinion::run(&context, start, end, &fn, &done, &table, visit);
    };
    if (run(1, 4) || run(0, 0) || run(0, -1)) return 1;
    done.value = &impl;
    if (run(0, 4)) return 2;
    done.value = nullptr;
    fn.value = nullptr;
    if (run(0, 4)) return 3;
    fn.value = &impl;
    impl = nullptr;
    if (run(0, 4)) return 4;
    impl = &table;
    table.task = nullptr;
    if (run(0, 4)) return 5;
    table.task = visit;
    if (calls || context.mode != 2) return 6;
    for (int n : {1, 2, 31, 256, 2048, 8192}) {
        context.mode = 2;
        calls = 0;
        if (!run(0, n) || context.mode != 3 || calls != n || run(0, n)) return 7;
    }
    std::puts("opinion: callback ordering, completion, fallback passed");
}
