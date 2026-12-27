// unwind_tests.cpp — an exception thrown by the original target must unwind
// through shadow_hook, which calls it while holding a frame (shadow_hook.S).
//
// The hook runs in place, from a CALL, as at EU4 0x93ff47. Between it and the
// catcher is unwind_call_hook; around that, unwind_caller keeps a test value in
// every nonvolatile register: a correct unwind restores them, a guessed one
// leaves them as the deeper frames set them.
//
// The stubs that are copied next to the game and entered by a jump
// (parallel_loops.S, scheduler_wait.S) are not here: they have no return
// address for the unwinder, see the notes in those files.

#include <cstddef>
#include <cstdint>
#include <cstdio>

#include "unwind_fixture.hpp"

extern "C" {
void knowledge_shadow_hook();
extern void* knowledge_original_target;
void knowledge_shadow_verify(void* current, void* other, void* relation) noexcept;
}

namespace {

int calls = 0;

void original_returns() {
    ++calls;
}

void original_throws() {
    ++calls;
    throw 42;
}

int body(void* pointer) {
    try {
        unwind_call_hook(reinterpret_cast<void*>(&knowledge_shadow_hook), pointer);
    } catch (int) {
        return 3;  // the original's exception came through the hook
    }
    return static_cast<int>(static_cast<UnwindProbe*>(pointer)->returned);
}

int fail(const char* message) {
    std::printf("FAIL: %s\n", message);
    return 1;
}

}  // namespace

// The plugin's symbols, as the hook sees them. Its own functions live in files
// this test does not link.
extern "C" {
void* knowledge_original_target = nullptr;
void knowledge_shadow_verify(void*, void*, void*) noexcept {}
}

int main() {
    std::setvbuf(stdout, nullptr, _IONBF, 0);
    int failures = 0;
    UnwindProbe probe;

    knowledge_original_target = reinterpret_cast<void*>(&original_returns);
    calls = 0;
    if (unwind_run(body, &probe, "shadow_hook, original returns", failures) != 1 || calls != 1)
        return fail("shadow_hook: did not pass a return through");

    knowledge_original_target = reinterpret_cast<void*>(&original_throws);
    calls = 0;
    if (unwind_run(body, &probe, "shadow_hook, original throws", failures) != 3 || calls != 1)
        return fail("shadow_hook: the original's exception did not reach the caller");
    if (failures) return 1;

    std::puts("unwind tests passed: an exception unwinds through shadow_hook");
    return 0;
}
