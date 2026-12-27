// EU4 Steam 1.37.5: only ordinary task wrappers. The TLS-aware variants
// at 191d6e and 19223e must continue through the game scheduler.
template<unsigned Site, unsigned Table, unsigned Callback>
struct StrategyLoop {
    inline static std::atomic<unsigned> runs{0}, fallbacks{0};

    static std::uint64_t submit(void* ctx, void* extra, int first, int last, void* fn, void* done) {
        if (opinion::run(ctx, first, last, fn, done, reinterpret_cast<void*>(image + Table),
                         reinterpret_cast<opinion::Task>(image + Callback))) {
            if (runs.fetch_add(1, std::memory_order_relaxed) == 0)
                log("strategy site=%x first batch size=%d", Site, last);
            return 0;
        }
        if (fallbacks.fetch_add(1, std::memory_order_relaxed) == 0)
            log("strategy site=%x fallback", Site);
        return reinterpret_cast<opinion::Submit>(image + 0x1798a0)(ctx, extra, first, last, fn, done);
    }

    static void install() {
        constexpr unsigned char args[] = {
            0x4c,0x8b,0x4e,0x08,0x4c,0x2b,0x0e,0x49,0xc1,0xf9,0x03,0x48,
            0x8d,0x4d,0x00,0x48,0x89,0x4c,0x24,0x28,0x48,0x8d,0x4d,0xc0,
            0x48,0x89,0x4c,0x24,0x20,0x45,0x33,0xc0,0x48,0x8d,0x4d,0x80};
        constexpr unsigned char join[] = {
            0x8b,0x4d,0xa0,0x85,0xc9,0x74,0x20,0x83,0xe9,0x01,0x74,0x10,0x83,0xf9,0x01,0x75,0x3f};
        if (eu4build::detect() != eu4build::Build::steam ||
            !eu4build::code_matches(image, Site - sizeof args, args, sizeof args) ||
            !eu4build::code_matches(image, Site + 0x27, join, sizeof join)) {
            log("strategy site=%x REFUSED: expected Steam submit and join", Site);
            return;
        }
        static speedpatch::CallPatch patch;
        char reason[160]{};
        if (!speedpatch::prepare_call(reinterpret_cast<std::uint8_t*>(image + Site),
                reinterpret_cast<const void*>(image + 0x1798a0), reinterpret_cast<const void*>(&submit),
                patch, reason, sizeof reason) || !speedpatch::commit_call(patch, reason, sizeof reason)) {
            speedpatch::discard_call(patch);
            log("strategy site=%x REFUSED: %s", Site, reason);
            return;
        }
        log("strategy site=%x installed (experimental)", Site);
    }
};
using StrategyA = StrategyLoop<0x191b3d, 0x1c41458, 0x1945c0>;
using StrategyB = StrategyLoop<0x19200d, 0x1c414e8, 0x194400>;
