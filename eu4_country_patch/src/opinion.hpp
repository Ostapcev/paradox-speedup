#pragma once
#include <cstdint>
#include <cstring>

namespace opinion {
using Task = void (*)(void*, int*);
using Submit = std::uint64_t (*)(void*, void*, int, int, void*, void*);

template<class T>
T read(void* p, int offset) noexcept {
    T value;
    std::memcpy(&value, static_cast<unsigned char*>(p) + offset, sizeof value);
    return value;
}

// Only ordinary Steam task wrappers. The other branch sets worker TLS.
inline bool run(void* context, int begin, int end, void* function, void* done,
                void* expected_table, Task expected_task) {
    if (!context || !function || !done || begin != 0 || end <= 0 ||
        read<int>(context, 0x20) != 2 || read<void*>(done, 0x38)) return false;
    void* impl = read<void*>(function, 0x38);
    if (!impl || !expected_table || read<void*>(impl, 0) != expected_table ||
        !expected_task || read<Task>(expected_table, 16) != expected_task) return false;
    for (int i = 0; i < end; ++i) {
        int argument = i;
        expected_task(impl, &argument);
    }
    // The caller destroys both functions and the context. Skip only its join.
    const int completed = 3;
    std::memcpy(static_cast<unsigned char*>(context) + 0x20, &completed, sizeof completed);
    return true;
}
}
