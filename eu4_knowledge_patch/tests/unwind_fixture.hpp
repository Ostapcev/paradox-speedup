// unwind_fixture.hpp — helpers of the unwind tests; the code is in unwind_fixture.S.
#pragma once

#include <cstdint>
#include <cstdio>

extern "C" {
// Calls body(argument) with a test value in every nonvolatile register and
// returns (changed registers << 8) | body result. Bit N of the mask is for
// RBX, RSI, RDI, R12, R13, R14, R15 in that order.
int unwind_caller(int (*body)(void*), void* argument);
// A frame with unwind info between its caller and a hook: calls
// hook(argument, argument) and returns the hook's RAX. RDI = argument.
std::uint64_t unwind_call_hook(void* hook, void* argument);
}

// What the fixtures pass around: +0x08 gets 1 by unwind_call_hook before the hook runs.
struct UnwindProbe {
    void* reserved = nullptr;
    std::uint64_t returned = 0;
};
static_assert(offsetof(UnwindProbe, returned) == 8, "unwind_call_hook writes +0x08");

constexpr const char* const unwind_register_names[] = {
    "RBX", "RSI", "RDI", "R12", "R13", "R14", "R15"};

// Runs body under unwind_caller and returns its result. A nonvolatile register
// that was not restored is reported and added to failures.
inline int unwind_run(int (*body)(void*), void* argument, const char* name, int& failures) {
    const int packed = unwind_caller(body, argument);
    unsigned changed = static_cast<unsigned>(packed >> 8) & 0x7F;
    for (unsigned bit = 0; bit < 7; ++bit)
        if (changed & (1u << bit)) {
            std::printf("FAIL: %s: %s was not restored\n", name, unwind_register_names[bit]);
            ++failures;
        }
    return packed & 0xFF;
}
