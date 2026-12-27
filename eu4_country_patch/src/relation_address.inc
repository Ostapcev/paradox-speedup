// Steam 1.37.5. Only the four straight-line address lookups at the head of
// the monthly relation loop. Keep the null branch and all three game calls.
void install_relation_address() {
    constexpr unsigned char expected[] = {
        0x44,0x8b,0xee,0x8b,0xd6,0x48,0x8d,0x4f,0x18,0xe8,0xd2,0x5b,0xdd,0xff,
        0x48,0x85,0xc0,0x0f,0x84,0x03,0x01,0x00,0x00,
        0x41,0x8b,0xd5,0x48,0x8d,0x4f,0x18,0xe8,0xbd,0x5b,0xdd,0xff,
        0x48,0x8b,0xc8,0xe8,0xa5,0x34,0x77,0x00,
        0x41,0x8b,0xd5,0x48,0x8d,0x4f,0x18,0xe8,0xa9,0x5b,0xdd,0xff,
        0x48,0x8b,0xc8,0xe8,0x31,0x34,0x77,0x00,0x41,0x8b,0xde,
        0x48,0x8d,0x4f,0x18,0x41,0x8b,0xd5,0xe8,0x92,0x5b,0xdd,0xff,
        0x48,0x8b,0xc8,0xe8,0xca,0xbe,0x77,0x00};
    constexpr unsigned char getter[] = {
        0x48,0x8b,0x01,0x48,0x8d,0x14,0xd2,0x48,0x8d,0x04,0xd0,0xc3};
    constexpr unsigned site = 0x2f40e0;
    if (eu4build::detect() != eu4build::Build::steam ||
        !eu4build::code_matches(image, site, expected, sizeof expected) ||
        !eu4build::code_matches(image, 0xc9cc0, getter, sizeof getter)) {
        log("relation_address REFUSED: incompatible loop or getter");
        return;
    }
    // R13D = ESI zero-extends the index. Reload the vector after each
    // mutating call. Only the null test can reuse RAX without a reload.
    constexpr unsigned char address[] = {
        0x49,0x6b,0xc5,0x48,  // imul rax,r13,72
        0x48,0x03,0x47,0x18, // add rax,[rdi+18h]
        0x0f,0x1f,0x40,0x00};
    constexpr unsigned char reuse[] = {
        0x66,0x0f,0x1f,0x84,0,0,0,0,0,0x0f,0x1f,0};
    unsigned char code[sizeof expected];
    std::memcpy(code, expected, sizeof code);
    std::memcpy(code+3, address, 8);
    std::memcpy(code+11, reuse+9, 3);
    std::memcpy(code+0x17, reuse, sizeof reuse);
    std::memcpy(code+0x2b, address, sizeof address);
    std::memcpy(code+0x42, address, sizeof address);
    auto* target = reinterpret_cast<void*>(image+site);
    DWORD old, ignored;
    if (!VirtualProtect(target, sizeof code, PAGE_EXECUTE_READWRITE, &old)) {
        log("relation_address REFUSED: protection error");
        return;
    }
    std::memcpy(target, code, sizeof code);
    if (!FlushInstructionCache(GetCurrentProcess(), target, sizeof code)) {
        std::memcpy(target, expected, sizeof code);
        FlushInstructionCache(GetCurrentProcess(), target, sizeof code);
        log("relation_address REFUSED: instruction cache flush failed");
    } else {
        log("relation_address installed (experimental)");
    }
    if (!VirtualProtect(target, sizeof code, old, &ignored))
        log("relation_address protection restore failed");
}
