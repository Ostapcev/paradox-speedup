.intel_syntax
.text

/*
 * Fixtures for the unwind tests (unwind_fixture.hpp): knowledge/tests/unwind_tests.cpp
 * and trigger/tests/trigger_hook_tests.cpp.
 */

/*
 * unwind_caller(body, argument) calls a C++ function with every nonvolatile
 * register holding a test value and returns (changed registers << 8) | body
 * result. Bit N of the mask is for RBX, RSI, RDI, R12, R13, R14, R15 in that
 * order. A correct unwind restores the registers from this frame; a walk that
 * guesses leaves them as the deeper frames left them.
 */
.globl unwind_caller
unwind_caller:
    .seh_proc unwind_caller
    push rbx
    .seh_pushreg rbx
    push rsi
    .seh_pushreg rsi
    push rdi
    .seh_pushreg rdi
    push r12
    .seh_pushreg r12
    push r13
    .seh_pushreg r13
    push r14
    .seh_pushreg r14
    push r15
    .seh_pushreg r15
    sub rsp, 0x30
    .seh_stackalloc 0x30
    .seh_endprologue
    mov rax, rcx
    mov rcx, rdx
    mov rbx, 0x1111111111111111
    mov rsi, 0x2222222222222222
    mov rdi, 0x3333333333333333
    mov r12, 0x4444444444444444
    mov r13, 0x5555555555555555
    mov r14, 0x6666666666666666
    mov r15, 0x7777777777777777
    call rax
    mov r11d, eax                    /* body result */
    xor eax, eax                     /* mask of changed registers */
    mov r10, 0x1111111111111111
    cmp rbx, r10
    je unwind_caller_rsi
    bts eax, 0
unwind_caller_rsi:
    mov r10, 0x2222222222222222
    cmp rsi, r10
    je unwind_caller_rdi
    bts eax, 1
unwind_caller_rdi:
    mov r10, 0x3333333333333333
    cmp rdi, r10
    je unwind_caller_r12
    bts eax, 2
unwind_caller_r12:
    mov r10, 0x4444444444444444
    cmp r12, r10
    je unwind_caller_r13
    bts eax, 3
unwind_caller_r13:
    mov r10, 0x5555555555555555
    cmp r13, r10
    je unwind_caller_r14
    bts eax, 4
unwind_caller_r14:
    mov r10, 0x6666666666666666
    cmp r14, r10
    je unwind_caller_r15
    bts eax, 5
unwind_caller_r15:
    mov r10, 0x7777777777777777
    cmp r15, r10
    je unwind_caller_done
    bts eax, 6
unwind_caller_done:
    shl eax, 8
    or eax, r11d
    add rsp, 0x30
    pop r15
    pop r14
    pop r13
    pop r12
    pop rdi
    pop rsi
    pop rbx
    ret
    .seh_endproc

/*
 * unwind_call_hook(hook, argument): a frame with unwind info between the
 * caller and a hook. RBX and RDI are changed and saved here, so a guessed
 * unwind that skips this frame is seen. The hook is called as hook(argument,
 * argument); RDI = argument is what the shadow hook passes on. *argument+8
 * (UnwindProbe::returned) gets 1 before the call. Returns the hook's RAX.
 */
.globl unwind_call_hook
unwind_call_hook:
    .seh_proc unwind_call_hook
    push rbx
    .seh_pushreg rbx
    push rdi
    .seh_pushreg rdi
    sub rsp, 0x28
    .seh_stackalloc 0x28
    .seh_endprologue
    mov rbx, rdx
    mov rdi, rdx
    mov rax, rcx
    mov rcx, rdx
    mov qword ptr [rbx + 8], 1
    call rax
    add rsp, 0x28
    pop rdi
    pop rbx
    ret
    .seh_endproc
