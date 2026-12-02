// Stellaris Cmpc Patch 0.4.0, Stellaris 4.5.4 x64 — кэш условий «посчитать ⋚ число» в пределах микротика
// (МЕНЯЕТ ПОВЕДЕНИЕ, очень мало).
//
// Что в игре (stellaris.exe 4.5.4.1b4f): vtable 142536320, слот +0x18 = 141952080 — условие «посчитать (count_*/значение)
// и сравнить с числом»; подсчёт через общий перебор 140348850/14034a6c0. ~6 % главного потока. Пробник trig_patch:
// 52–58 % вызовов повторяют ключ (узел + первые 0x40 байт контекста) в том же микротике, из них 0,03 % с другим ответом.
//
// Плагин: слот +0x18 → cmp_eval. Ключ — хеш (узел, 0x40 байт контекста); эпоха — день*16 + микротик ([[14311b708]+0xc4],
// +8). В той же эпохе повторный ключ получает запомненный ответ. Ячейка одна 64-битная: старшие 31 бит хеша | эпоха 32 | ответ.
// Имя «cmpc» — чтобы DLL грузилась раньше stellaris_tdisp_patch (tdisp вшивает адрес слота +0x18 в свои переходники).
// 0.2.0: кэш действует только (а) внутри шага тика 140251780 (вызов 140a21f91 и хвостовой jmp 140963acc) — при создании
// галактики время стоит на месте, и вся стартовая генерация шла одной «эпохой» (тень: ~15 тыс. неверных ответов,
// циклы while по 100 раз — население умножалось); (б) пока не выполнялся ни один скриптовый эффект: слот +0x48
// (Execute) всех 751 vtable эффектов (effect_vtables.hpp) ведёт через переходник, увеличивающий cmc_gen, а cmc_gen
// входит в ключ. Так while/if с подсчётом после create_pop и т. п. видят новое значение.
// 0.3.0: эффекты ищутся в самой игре, а не по списку: у всех объектов effect_db общие базовые методы 1403ae790 и
// 1403ae820 (4.5.4: слоты +0x98 и +0xa8). На 4.5.4 таких vtable 1093, в старом списке было 751 (не хватало 338
// классов из регистраций, в основном every_/random_/ordered_). На 4.6.x слоты сдвинуты на 0x10, Execute — +0x58.
// Проверено по exe: все регистрации effect_db (1403ac230) создают объект с этими методами. Лишняя обёртка только
// чаще сбрасывает кэш. Число vtable сверяется для каждой сборки, иначе отказ.
// 0.4.0: на 4.6.1 тень давала ~0,8 % неверных ответов (4.5.4: ~0,17 %). Разбор в игре: все расхождения — узлы с
// булевым подузлом AND (vtable 2529408 на 4.6.1), повторный расчёт сразу же даёт тот же ответ, поток тот же;
// у всех в ctx+0x30/+0x38 указатели на области видимости на стеке. Ключ по 0x40 байтам принимал разные родительские
// области за одну. Теперь ключ строится по их содержимому (chain_hash). Тень 3 игровых месяца: ошибок 0,007 %
// (было 0,76 %), повторов 41 % от прежних. Вариант «стековые поля не учитывать» — 0,62 %, «такие вызовы не кэшировать» —
// почти без повторов.
// Цена правильного ключа (4.6.1, то же сохранение, режим переключался на лету): без кэша 1000–1160 тактов на вызов,
// кэш 0.4.0 ~1520 (на 30 % медленнее при 19 % вызовов из кэша), тень ~1660, ошибок в тени 0,01–0,05 %. Кэш быстрым был
// только с неверным ключом. Поэтому оба ключа: [cmpc] key=fast (по умолчанию, как 0.3.0: 0x40 байт ctx, на 4.6.1
// ~0,8 % неверных ответов) или key=exact (верный, медленнее игры). cmc_exact (rva в логе) переключает на лету.
// [cmpc] mode=off / on / shadow. cmc_mode (rva в логе): 0 — игра, 1 — кэш, 2 — тень (всегда игра + сверка).

#include <windows.h>

#include "stellaris_plugin.hpp"

#include <atomic>
#include <cstdint>
#include <cstring>
#include <intrin.h>

#include "call_patch.hpp"

extern "C" {
std::int64_t cmc_mode = 0;
std::uint64_t cmc_gen = 0;   // растёт при каждом выполнении эффекта (переходники)
std::int64_t cmc_tick = 0;   // > 0 — идёт шаг тика
std::int64_t cmc_exact = 0;  // 1 — ключ по содержимому областей (key=exact), 0 — по 0x40 байтам ctx (key=fast)
void cmc_step(void* gs, void* arg);
bool cmp_eval(void* node, const std::uint8_t* ctx);
}

namespace {

constexpr std::uint64_t kVtable = 0x142536320;  // слот +0x18
constexpr std::uint64_t kEval = 0x141952080;
constexpr std::uint32_t kBits = 20;

using EvalFn = bool (*)(void*, const std::uint8_t*);
EvalFn original = nullptr;
const std::uint8_t* const* g_clock = nullptr;
std::atomic<std::uint64_t>* table = nullptr;
std::atomic<long long> c_calls{0}, c_hit{0}, c_mis{0}, c_t{0};
thread_local long long l_calls = 0, l_hit = 0, l_t = 0, l_off = 0;
std::atomic<long long> rep_qpc{0};
LARGE_INTEGER freq{};
using StepFn = void (*)(void*, void*);
StepFn step_orig = nullptr;
constexpr std::uint64_t kStep = 0x140251780;
constexpr std::uint64_t kStepCall = 0x140a21f91;  // call 140251780
constexpr std::uint64_t kStepJmp = 0x140963acc;   // jmp 140251780 (хвостовой)
std::atomic<long long> c_off{0};

inline std::uint64_t mix(std::uint64_t h, std::uint64_t v) {
    h ^= v + 0x9e3779b97f4a7c15ull + (h << 6) + (h >> 2);
    return h;
}

// Ключ по цепочке областей видимости. В ctx+0x30/+0x38 (иногда +0x28) лежат указатели на родительские области
// (prev/from), а они — локальные переменные на стеке: под одним адресом в разное время оказываются разные области.
// Поэтому области на (выделенном) стеке текущего потока обходятся по ссылкам, каждая один раз (до 16), а указатель
// на такую область заменяется её номером в порядке обхода; хешируется содержимое всех обойдённых областей.
// Остальные поля (объекты игры в куче) берутся как есть. (Рекурсия без учёта повторов росла экспоненциально:
// q5–q7 часто ведут к одной и той же области, и кэш становился вдвое медленнее игры.)
std::uint64_t chain_hash(const std::uint8_t* ctx, std::uint64_t lo, std::uint64_t hi, std::uint64_t committed) {
    const std::uint8_t* seen[16];
    int n = 1;
    seen[0] = ctx;
    std::uint64_t h = 0x7f4a7c15u;
    for (int k = 0; k < n; ++k) {
        for (int i = 0; i < 8; ++i) {
            std::uint64_t q;
            std::memcpy(&q, seen[k] + 8 * i, 8);
            if (q - lo >= hi - lo) {
                h = mix(h, q);
                continue;
            }
            int id = -1;
            for (int j = 0; j < n; ++j)
                if (reinterpret_cast<std::uint64_t>(seen[j]) == q) { id = j; break; }
            if (id < 0 && n < 16 && q >= committed && q + 0x40 <= hi) {
                seen[n] = reinterpret_cast<const std::uint8_t*>(q);
                id = n++;
            }
            h = mix(h, id >= 0 ? 0x5c0be000u + static_cast<unsigned>(id) : q);
        }
    }
    return mix(h, static_cast<std::uint64_t>(n));
}

constexpr std::uint64_t kEffA = 0x1403ae790, kEffB = 0x1403ae820;
constexpr std::uint64_t kEffRun = 0x1403ae37d;  // call [rax+0xa8]; ...; call [rax+0x48] (Execute)

// vtable эффектов в .rdata игры: слоты a и b равны базовым методам
std::size_t find_effects(std::size_t a, std::size_t b, std::uint64_t** out, std::size_t cap) {
    auto* const image = reinterpret_cast<std::uint8_t*>(splug::state().image);
    const auto fa = reinterpret_cast<std::uint64_t>(splug::rva(kEffA));
    const auto fb = reinterpret_cast<std::uint64_t>(splug::rva(kEffB));
    if (!fa || !fb) return 0;
    const auto* dos = reinterpret_cast<const IMAGE_DOS_HEADER*>(image);
    const auto* nt = reinterpret_cast<const IMAGE_NT_HEADERS64*>(image + dos->e_lfanew);
    const auto* sec = IMAGE_FIRST_SECTION(nt);
    std::size_t n = 0;
    for (unsigned i = 0; i < nt->FileHeader.NumberOfSections; ++i) {
        if (std::memcmp(sec[i].Name, ".rdata\0", 7) != 0) continue;
        auto* q = reinterpret_cast<std::uint64_t*>(image + sec[i].VirtualAddress);
        const std::size_t count = sec[i].Misc.VirtualSize / 8;
        for (std::size_t k = 0; k + b < count; ++k) {
            if (q[k + a] != fa || q[k + b] != fb) continue;
            if (n < cap) out[n] = q + k;
            ++n;
        }
    }
    return n;
}

bool in_text(std::uint64_t p) {
    const auto image = splug::state().image;
    const auto* dos = reinterpret_cast<const IMAGE_DOS_HEADER*>(image);
    const auto* nt = reinterpret_cast<const IMAGE_NT_HEADERS64*>(image + dos->e_lfanew);
    const auto* sec = IMAGE_FIRST_SECTION(nt);  // первая секция — .text
    return p >= image + sec->VirtualAddress && p < image + sec->VirtualAddress + sec->Misc.VirtualSize;
}

inline std::uint32_t epoch_now() {
    const std::uint8_t* c = *g_clock;
    std::uint32_t d = 0, m = 0;
    if (c) {
        std::memcpy(&d, c + 0xc4, 4);
        std::memcpy(&m, c + 8, 4);
    }
    return d * 16 + (m & 15) + 1;
}

void report() {
    c_calls.fetch_add(l_calls, std::memory_order_relaxed);
    c_hit.fetch_add(l_hit, std::memory_order_relaxed);
    c_t.fetch_add(l_t, std::memory_order_relaxed);
    c_off.fetch_add(l_off, std::memory_order_relaxed);
    l_calls = l_hit = l_t = l_off = 0;
    LARGE_INTEGER q;
    QueryPerformanceCounter(&q);
    long long last = rep_qpc.load();
    if (last == 0) {
        rep_qpc.compare_exchange_strong(last, q.QuadPart);
        return;
    }
    static std::int64_t win_mode = -1;
    const bool switched = win_mode != -1 && win_mode != cmc_mode;
    if ((q.QuadPart - last < 60 * freq.QuadPart && !switched) || !rep_qpc.compare_exchange_strong(last, q.QuadPart))
        return;
    const std::int64_t shown = win_mode == -1 ? cmc_mode : win_mode;
    win_mode = cmc_mode;
    const double secs = static_cast<double>(q.QuadPart - last) / static_cast<double>(freq.QuadPart);
    const std::uint8_t* c = *g_clock;
    std::uint32_t day = 0;
    if (c) std::memcpy(&day, c + 0xc4, 4);
    splug::log("mode %lld: %.0f s, %.0f Mcyc in condition | calls %lld, same-microtick repeats %lld, mismatches %lld, outside tick %lld, effect gen %llu, day %u",
               static_cast<long long>(shown), secs, c_t.exchange(0) / 1e6, c_calls.exchange(0), c_hit.exchange(0),
               c_mis.load(), c_off.exchange(0), static_cast<unsigned long long>(cmc_gen), day);
}

void install(HMODULE module) {
    if (!splug::init(module, L"stellaris_cmpc_patch")) return;
    QueryPerformanceFrequency(&freq);
    const auto mode = splug::ini_mode(L"cmpc", L"mode", L"off");
    cmc_exact = splug::ini_string(L"cmpc", L"key", L"fast") == L"exact" ? 1 : 0;
    splug::log("stellaris_cmpc_patch 0.4.0: build %s, mode=%s, key=%s, cmc_mode at rva %llx, cmc_exact at rva %llx",
               splug::state().build, splug::mode_name(mode), cmc_exact ? "exact" : "fast",
               static_cast<unsigned long long>(reinterpret_cast<std::uintptr_t>(&cmc_mode) -
                                               reinterpret_cast<std::uintptr_t>(module)),
               static_cast<unsigned long long>(reinterpret_cast<std::uintptr_t>(&cmc_exact) -
                                               reinterpret_cast<std::uintptr_t>(module)));
    if (mode == splug::Mode::off) return;
    auto* vtable = splug::rva<std::uint8_t>(kVtable);
    auto* slot = reinterpret_cast<std::uint64_t*>(vtable ? vtable + 0x18 : nullptr);
    auto* eval = splug::rva(kEval);
    if (!slot || !eval) {
        splug::log("REFUSED: eval slot unmapped on this build; no bytes changed");
        return;
    }
    if (*slot != reinterpret_cast<std::uint64_t>(eval)) {
        splug::log("REFUSED: vtable slot differs (another plugin loaded first?)");
        return;
    }
    table = static_cast<std::atomic<std::uint64_t>*>(
        VirtualAlloc(nullptr, sizeof(std::uint64_t) << kBits, MEM_COMMIT | MEM_RESERVE, PAGE_READWRITE));
    if (!table) return;
    g_clock = splug::rva<const std::uint8_t*>(0x14311b708);
    if (!g_clock) {
        splug::log("REFUSED: clock pointer unmapped on this build; no bytes changed");
        return;
    }
    original = reinterpret_cast<EvalFn>(eval);
    // шаг тика: call и хвостовой jmp на 140251780
    {
        std::uint8_t* call_site = splug::rva<std::uint8_t>(kStepCall);
        std::uint8_t* jmp_site = splug::rva<std::uint8_t>(kStepJmp);
        auto* step = splug::rva(kStep);
        if (!call_site || !jmp_site || !step || call_site[0] != 0xE8 ||
            splug::call_target(call_site) != step || jmp_site[0] != 0xE9 ||
            splug::call_target(jmp_site) != step) {
            splug::log("REFUSED: tick step call/jmp bytes differ; no bytes changed");
            return;
        }
        step_orig = reinterpret_cast<StepFn>(splug::rva(kStep));
        std::uint8_t expect_call[5], expect_jmp[5];
        std::memcpy(expect_call, call_site, 5);
        std::memcpy(expect_jmp, jmp_site, 5);
        splug::CallPatch pc{}, pj{};
        if (const char* e = splug::prepare_call(call_site, expect_call, reinterpret_cast<const void*>(&cmc_step), pc)) {
            splug::log("REFUSED: tick call: %s", e);
            return;
        }
        if (const char* e = splug::prepare_call(jmp_site, expect_jmp, reinterpret_cast<const void*>(&cmc_step), pj)) {
            splug::log("REFUSED: tick jmp: %s", e);
            return;
        }
        pj.replacement[0] = 0xE9;  // остаётся хвостовым переходом
        // переходники эффектов. Кэш верен, только если обёрнуты ВСЕ эффекты, поэтому сначала проверка, потом запись.
        std::size_t expected = 0;
        switch (stellarisbuild::detect_build()) {
            case stellarisbuild::Build::v454: expected = 1093; break;
            case stellarisbuild::Build::v460: expected = 1157; break;
            case stellarisbuild::Build::v461: expected = 1160; break;
            default: break;
        }
        const std::uint32_t exec_off = splug::off(0x48, 0x58), b_off = splug::off(0xa8, 0xb8);
        const std::uint8_t* run = splug::rva(kEffRun);
        const std::uint8_t call_b[6] = {0xff, 0x90, static_cast<std::uint8_t>(b_off), 0, 0, 0};
        const std::uint8_t call_exec[3] = {0xff, 0x50, static_cast<std::uint8_t>(exec_off)};
        static std::uint64_t* vts[2048];
        const std::size_t n = find_effects(splug::off(0x98, 0xa8) / 8, b_off / 8, vts, 2048);
        bool good = n == expected && n && run && std::memcmp(run, call_b, 6) == 0 &&
                    std::memcmp(run + 0x13, call_exec, 3) == 0;
        for (std::size_t i = 0; good && i < n; ++i) good = in_text(vts[i][exec_off / 8]);
        if (!good) {
            splug::log("REFUSED: effect vtables %zu, expected %zu on this build; no bytes changed", n, expected);
            return;
        }
        auto* thunks = static_cast<std::uint8_t*>(
            VirtualAlloc(nullptr, n * 32, MEM_COMMIT | MEM_RESERVE, PAGE_EXECUTE_READWRITE));
        if (!thunks) {
            splug::log("REFUSED: no memory for effect thunks");
            return;
        }
        std::size_t ok = 0;
        for (std::size_t i = 0; i < n; ++i) {
            std::uint64_t* exec = vts[i] + exec_off / 8;
            std::uint8_t* t = thunks + i * 32;
            const std::uint64_t gen_addr = reinterpret_cast<std::uint64_t>(&cmc_gen);
            const std::uint64_t target = *exec;
            t[0] = 0x48; t[1] = 0xB8; std::memcpy(t + 2, &gen_addr, 8);   // mov rax, &cmc_gen
            t[10] = 0x48; t[11] = 0xFF; t[12] = 0x00;                       // inc qword [rax]
            t[13] = 0x48; t[14] = 0xB8; std::memcpy(t + 15, &target, 8);  // mov rax, execute
            t[23] = 0xFF; t[24] = 0xE0;                                     // jmp rax
            const auto addr = reinterpret_cast<std::uint64_t>(t);
            if (splug::write_bytes(exec, &addr, 8)) ++ok;
        }
        FlushInstructionCache(GetCurrentProcess(), thunks, n * 32);
        if (ok != n) {
            splug::log("REFUSED: effect thunks %zu of %zu written; cache stays off", ok, n);
            return;
        }
        if (!splug::commit_call(pc) || !splug::commit_call(pj)) {
            splug::log("REFUSED: cannot patch tick step (effect thunks %zu already set)", ok);
            return;
        }
        splug::log("tick step hooked (%llx call, %llx jmp); effect Execute thunks %zu of %zu vtables",
                   static_cast<unsigned long long>(kStepCall), static_cast<unsigned long long>(kStepJmp), ok, n);
    }
    cmc_mode = mode == splug::Mode::on ? 1 : 2;
    const auto hook = reinterpret_cast<std::uint64_t>(&cmp_eval);
    if (!splug::write_bytes(slot, &hook, 8)) {
        splug::log("REFUSED: cannot write vtable slot");
        cmc_mode = 0;
        return;
    }
    splug::log("installed: vtable slot %llx -> cmp_eval, mode %lld", static_cast<unsigned long long>(kVtable + 0x18),
               static_cast<long long>(cmc_mode));
}

inline bool body(void* node, const std::uint8_t* ctx, std::int64_t mode) {
    if (!ctx || !*g_clock || cmc_tick <= 0) {
        if (mode == 1) ++l_off;
        return original(node, ctx);
    }
    const std::uint64_t gen = cmc_gen;
    std::uint64_t h = reinterpret_cast<std::uint64_t>(node);
    if (cmc_exact) {
        const std::uint64_t hi = __readgsqword(8), lo = __readgsqword(0x1478), committed = __readgsqword(0x10);
        h = mix(h, chain_hash(ctx, lo, hi, committed));
    } else {
        for (int i = 0; i < 8; ++i) {
            std::uint64_t q;
            std::memcpy(&q, ctx + 8 * i, 8);
            h = mix(h, q);
        }
    }
    h = mix(h, 0x51ed27f1u);
    h = mix(h, gen);
    const std::uint64_t ep = epoch_now();
    const std::uint64_t key = ((h >> 33) << 33) | (ep << 1);
    std::atomic<std::uint64_t>& cell = table[h & ((1u << kBits) - 1)];
    const std::uint64_t cur = cell.load(std::memory_order_relaxed);
    const bool have = (cur & ~1ull) == key;
    if (have) {
        ++l_hit;
        if (mode == 1) return (cur & 1) != 0;
    }
    const bool r = original(node, ctx);
    if (have) {
        if (r != ((cur & 1) != 0)) c_mis.fetch_add(1, std::memory_order_relaxed);
    } else if (epoch_now() == ep && cmc_gen == gen) {
        cell.store(key | (r ? 1 : 0), std::memory_order_relaxed);
    }
    return r;
}

}  // namespace

extern "C" void cmc_step(void* gs, void* arg) {
    ++cmc_tick;
    step_orig(gs, arg);
    --cmc_tick;
}

extern "C" bool cmp_eval(void* node, const std::uint8_t* ctx) {
    const std::int64_t mode = cmc_mode;
    const unsigned long long t0 = __rdtsc();
    const bool r = mode == 0 ? original(node, ctx) : body(node, ctx, mode);
    l_t += static_cast<long long>(__rdtsc() - t0);
    if ((++l_calls & 0xffff) == 0) report();
    return r;
}

BOOL WINAPI DllMain(HINSTANCE module, DWORD reason, LPVOID) {
    if (reason == DLL_PROCESS_ATTACH) {
        DisableThreadLibraryCalls(module);
        install(module);
    }
    return TRUE;
}
