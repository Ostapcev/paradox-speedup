// Installs the plugin on an eu4.exe image mapped without running it, then checks the build-menu
// hooks. Build as eu4.exe (the plugin checks the name): eu4.exe GAME_EXE
#include <windows.h>

namespace {
HMODULE game = nullptr;
HMODULE test_module_handle(const wchar_t* name) { return name ? nullptr : game; }
}  // namespace
#define GetModuleHandleW test_module_handle
#include "../src/eu4_render_patch.cpp"
#undef GetModuleHandleW

#include <cstdio>

namespace {
int failures = 0;
#define CHECK(x) do { if (!(x)) { ++failures; std::printf("FAIL line %d: %s\n", __LINE__, #x); } } while (0)

// what the game does in one full pass: drop the icon if the window is shown and nothing is chosen
std::uint8_t view[0x100], window[0x100];
bool icon = false;
int provinces = 0, maps = 0, tooltips = 0;
bool macro_null = false;
void* get_view(void*) { return macro_null ? nullptr : view; }
void fake_province(std::uint64_t, std::uint64_t, std::uint64_t, std::uint64_t, std::uint64_t,
    std::uint64_t, std::uint64_t, std::uint64_t, std::uint64_t, std::uint64_t, std::uint64_t,
    std::uint64_t, std::uint64_t, std::uint64_t) {
    ++provinces;
    if (window[0xf5]) icon = *reinterpret_cast<std::uint64_t*>(view + 0x40) != 0;
}
void fake_pass(void*, std::uint64_t, std::uint64_t) {
    icon_province_hook(0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0);
}
std::uint64_t fake_map(void*, void*, float, void*) { return ++maps; }
void fake_tooltip(std::uint64_t, std::uint64_t, std::uint64_t) { ++tooltips; }
void set(int offset, std::uint64_t v) { std::memcpy(view + offset, &v, 8); }
}  // namespace

int wmain(int, wchar_t** argv) {
    game = LoadLibraryExW(argv[1], nullptr, DONT_RESOLVE_DLL_REFERENCES);
    if (!game) return std::printf("cannot map %lu\n", GetLastError()), 2;
    CHECK(install_checked(nullptr) == 0);
    std::printf("build=%s status=%d\n", eu4build::name(), installation_status.load());
    CHECK(original_icon_pass != nullptr);
    CHECK(skip_map_update);

    // the call in the game reaches the hook
    auto* site = reinterpret_cast<std::uint8_t*>(image + eu4build::rva(0x11c83d4));
    std::int32_t rel;
    std::memcpy(&rel, site + 1, 4);
    CHECK(site[0] == 0xe8);
    CHECK(site + 5 + rel != reinterpret_cast<std::uint8_t*>(image + eu4build::rva(0x9f0140)));
    original_build_tooltip = fake_tooltip;
    auto call = reinterpret_cast<BuildTooltipFn>(site + 5 + rel);
    call(1, 0, 3);
    CHECK(tooltips == 0 && null_tooltips.load() == 1);
    call(1, 2, 3);
    CHECK(tooltips == 1 && null_tooltips.load() == 1);

    // speed 5, days passing
    static std::uint8_t state[0x2000];
    *reinterpret_cast<std::int32_t*>(state + 0x1e08) = 4;
    last_state = reinterpret_cast<decltype(last_state)>(state);
    last_day_gap = 1;
    void* vtable[0x200 / 8]{};
    vtable[0x178 / 8] = reinterpret_cast<void*>(&get_view);
    void* idler_object[] = {vtable};
    void* idler = idler_object;
    const auto w = reinterpret_cast<std::uint64_t>(window);
    original_icon_pass = fake_pass;
    original_icon_province = fake_province;
    original_map = fake_map;
    const auto pass = [&] {
        last_day = qpc_now();
        icon_pass_hook(nullptr, 0, reinterpret_cast<std::uint64_t>(idler));
        return provinces;
    };
    icon_interval_ticks = qpc_frequency * 1000;
    running_interval_ticks = qpc_frequency * 1000;
    set(0x30, w);
    set(0x38, 2);
    pass();
    icon_force_next = false;
    int before = pass();
    CHECK(pass() == before);  // throttled
    window[0xf5] = 1;
    set(0x40, 0x1234);
    CHECK(pass() == before + 1 && icon);  // building chosen: the pass runs at once
    CHECK(pass() == before + 1);
    set(0x40, 0);  // Esc: selection dropped, window still shown
    CHECK(pass() == before + 2 && !icon);
    window[0xf5] = 0;
    CHECK(pass() == before + 3 && !icon);
    CHECK(pass() == before + 3);
    macro_null = true;
    pass();
    macro_null = false;
    pass();
    set(0x30, 0);  // no window
    pass();
    set(0x30, w);
    icon_pass_hook(nullptr, 0, 0);

    // the frame skip takes the change too
    const auto map = [&] {
        last_scene = last_day = qpc_now();
        pending_dt = 0.0f;
        map_hook(nullptr, nullptr, 0.0f, idler);
        return maps;
    };
    map();
    before = map();
    CHECK(map() == before);
    window[0xf5] = 1;
    set(0x40, 0x1234);
    CHECK(map() == before + 1);
    CHECK(map() == before + 1);
    set(0x40, 0);
    CHECK(map() == before + 2);
    CHECK(map() == before + 2);
    set(0x78, 5);
    CHECK(map() == before + 3);
    std::printf("%s failures=%d\n", failures ? "FAILED" : "ok", failures);
    std::fflush(stdout);
    TerminateProcess(GetCurrentProcess(), failures ? 1 : 0);
}
