// stellaris_build.hpp — which stellaris.exe build is running, and where a 4.5.4 RVA lives in it.
//
// The plugins hook fixed addresses (RVAs) verified for the reference build:
//   4.5.4 (1b4f) "Cygnus": TimeDateStamp 0x6af23393, SizeOfImage 0x37fa000
//     SHA-256 d1621cbba5c502a64b2ac72feb3053978f1a92767a1da6b232771aa258e0cf5a
//   4.6.0 "Corona Borealis": TimeDateStamp 0x6af6bdec, SizeOfImage 0x3a4d000
//     SHA-256 3ed66fcc24df730c3caecdf86f3b18d3dcd504383825d25c42d28068ff2b79c1
// Other builds are supported through generated translation tables (same approach as the EU4
// GOG/EGS port): stellaris_<tag>_table.inc maps every reference RVA a plugin uses to the RVA
// in that build and stores the bytes that are equivalent to the reference bytes at that place
// (same instructions, branch and RIP-relative targets shifted).
//
//   stellarisbuild::detect(&stamp, &size) -> build name or nullptr (unknown build)
//   stellarisbuild::rva(ref_rva)          -> RVA in the running build, 0 if unknown/unmapped
//   stellarisbuild::at(image, ref_rva)    -> pointer into the running image, nullptr if unmapped
//   stellarisbuild::code_matches(image, ref_rva, ref_bytes, n)
//                                         -> the running build has the expected code there
//   stellarisbuild::rel32(site_end_ref, target_ref, out)
//                                         -> rel32 between translated addresses
//
// Known builds:
//   4.5.4.1b4f "Cygnus":          stamp 0x6af23393, SizeOfImage 0x37fa000 (reference)
//   4.6.0 "Corona Borealis":      stamp 0x6af6bdec, SizeOfImage 0x3a4d000 (table v460)
//   4.6.1.25d2 "Corona Borealis": stamp 0x6b07cc2b, SizeOfImage 0x3a5a000 (table v461; struct
//     fields the plugins use are where 4.6.0 has them)
// Every hook site is still compared byte for byte before it is changed; a site whose table
// window is shorter than the plugin's check makes the plugin refuse, nothing is patched.
#pragma once

#include <windows.h>

#include <cstddef>
#include <cstdint>
#include <cstring>

namespace stellarisbuild {

enum class Build { unknown, v454, v460, v461 };

struct Entry {
    std::uint32_t ref;      // RVA in the reference build (4.5.4)
    std::uint32_t ported;   // RVA in the translated build
    std::uint32_t length;   // verified equivalent bytes (0 = data address)
    const char* bytes;      // ported-build bytes for the window
};

inline constexpr Entry v460_table[] = {
#include "stellaris_v460_table.inc"
};

inline constexpr Entry v461_table[] = {
#include "stellaris_v461_table.inc"
};

// Build of the stellaris.exe image mapped at `image` (the running game, or a file mapped as
// an image by an offline checker).
inline Build detect_at(std::uintptr_t image, unsigned* stamp = nullptr,
                       unsigned* size = nullptr) noexcept {
    const auto* dos = reinterpret_cast<const IMAGE_DOS_HEADER*>(image);
    if (!dos || dos->e_magic != IMAGE_DOS_SIGNATURE || dos->e_lfanew <= 0 ||
        dos->e_lfanew > 0x100000) {
        return Build::unknown;
    }
    const auto* nt = reinterpret_cast<const IMAGE_NT_HEADERS64*>(image + dos->e_lfanew);
    if (nt->Signature != IMAGE_NT_SIGNATURE) return Build::unknown;
    const std::uint32_t z = nt->OptionalHeader.SizeOfImage;
    const std::uint32_t s = nt->FileHeader.TimeDateStamp;
    if (stamp) *stamp = s;
    if (size) *size = z;
    if (z == 0x37fa000 && s == 0x6af23393) return Build::v454;
    if (z == 0x3a4d000 && s == 0x6af6bdec) return Build::v460;
    if (z == 0x3a5a000 && s == 0x6b07cc2b) return Build::v461;
    return Build::unknown;
}

// Build of the running process's main image.
inline Build detect_build() noexcept {
    static const Build cached =
        detect_at(reinterpret_cast<std::uintptr_t>(GetModuleHandleW(nullptr)));
    return cached;
}

inline const char* name_of(Build build) noexcept {
    switch (build) {
        case Build::v454: return "4.5.4.1b4f";
        case Build::v460: return "4.6.0";
        case Build::v461: return "4.6.1";
        default: return nullptr;
    }
}

// Backward-compatible single-call detect: build name or nullptr for an unknown build.
inline const char* detect(unsigned* stamp = nullptr, unsigned* size = nullptr) noexcept {
    struct Cache { Build build; unsigned stamp, size; };
    static const Cache cached = [] {
        Cache c{};
        c.build = detect_at(reinterpret_cast<std::uintptr_t>(GetModuleHandleW(nullptr)),
                            &c.stamp, &c.size);
        return c;
    }();
    if (stamp) *stamp = cached.stamp;
    if (size) *size = cached.size;
    return name_of(cached.build);
}

inline const Entry* table_of(Build build, std::size_t* count) noexcept {
    switch (build) {
        case Build::v460:
            *count = sizeof(v460_table) / sizeof(v460_table[0]);
            return v460_table;
        case Build::v461:
            *count = sizeof(v461_table) / sizeof(v461_table[0]);
            return v461_table;
        default:
            *count = 0;
            return nullptr;
    }
}

// The table entry that covers a reference RVA: exact, or inside the verified bytes of an
// entry (for addresses written as base + offset). The end of a verified window is an
// instruction boundary, so it maps too.
inline const Entry* find_in(const Entry* table, std::size_t count,
                            std::uintptr_t ref_rva) noexcept {
    std::size_t lo = 0, hi = count;
    while (lo < hi) {
        const auto mid = (lo + hi) / 2;
        if (table[mid].ref <= ref_rva) lo = mid + 1; else hi = mid;
    }
    if (lo == 0) return nullptr;
    const Entry& e = table[lo - 1];
    if (e.ref == ref_rva || ref_rva <= e.ref + e.length) return &e;
    return nullptr;
}

inline const Entry* find(Build build, std::uintptr_t ref_rva) noexcept {
    std::size_t count = 0;
    const Entry* table = table_of(build, &count);
    return table ? find_in(table, count, ref_rva) : nullptr;
}

// Reverse lookup: reference RVA that maps to a ported RVA (0 if not in the table).
// Used to verify a call/jmp target on a ported build, where the rel32 displacement
// legitimately differs from the reference bytes.
inline std::uintptr_t ref_of(Build build, std::uintptr_t ported_rva) noexcept {
    std::size_t count = 0;
    const Entry* table = table_of(build, &count);
    if (!table) return 0;
    const Entry* range = nullptr;
    for (std::size_t i = 0; i < count; ++i) {
        const Entry& e = table[i];
        if (e.ported == ported_rva) return e.ref;
        if (e.ported < ported_rva && ported_rva <= e.ported + e.length) range = &e;
    }
    return range ? range->ref + (ported_rva - range->ported) : 0;
}

// RVA in the build of the image at `image` (0 for the reference build never happens:
// reference RVAs are returned unchanged).
inline std::uintptr_t rva_in(Build build, std::uintptr_t ref_rva) noexcept {
    if (build == Build::v454) return ref_rva;
    const Entry* e = find(build, ref_rva);
    return e ? e->ported + (ref_rva - e->ref) : 0;
}

inline std::uintptr_t rva_at(std::uintptr_t image, std::uintptr_t ref_rva) noexcept {
    return rva_in(detect_at(image), ref_rva);
}

inline std::uintptr_t rva(std::uintptr_t ref_rva) noexcept {
    return rva_in(detect_build(), ref_rva);
}

inline std::uint8_t* at(std::uintptr_t image, std::uintptr_t ref_rva) noexcept {
    const auto r = rva(ref_rva);
    return r ? reinterpret_cast<std::uint8_t*>(image + r) : nullptr;
}

inline bool code_matches_at(std::uintptr_t image, std::uintptr_t ref_rva,
                            const void* ref_bytes, std::size_t size) noexcept {
    const Build build = detect_at(image);
    if (build == Build::v454) {
        return std::memcmp(reinterpret_cast<const void*>(image + ref_rva), ref_bytes, size) == 0;
    }
    const Entry* e = find(build, ref_rva);
    if (!e) return false;
    const auto skip = ref_rva - e->ref;
    if (e->length == 0 && skip == 0) {
        // data (constant tables, strings): same contents, shifted address
        return std::memcmp(reinterpret_cast<const void*>(image + e->ported), ref_bytes, size) == 0;
    }
    if (skip + size > e->length) return false;
    return std::memcmp(reinterpret_cast<const void*>(image + e->ported + skip), e->bytes + skip,
                       size) == 0;
}

inline bool code_matches(std::uintptr_t image, std::uintptr_t ref_rva,
                         const void* ref_bytes, std::size_t size) noexcept {
    return code_matches_at(image, ref_rva, ref_bytes, size);
}

// rel32 displacement of a CALL/JMP at `site` (reference RVA) that targets `target`
// (reference RVA), in the running build. Used where a plugin writes or compares a rel32
// by value.
inline bool rel32(std::uintptr_t site_end_ref, std::uintptr_t target_ref,
                  std::int32_t& out) noexcept {
    const auto a = rva(site_end_ref), b = rva(target_ref);
    if (!a || !b) return false;
    out = static_cast<std::int32_t>(static_cast<std::intptr_t>(b) -
                                    static_cast<std::intptr_t>(a));
    return true;
}

}  // namespace stellarisbuild
