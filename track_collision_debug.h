#pragma once
#include "track_live.h"
#include <atomic>

namespace TrackCollisionDebug {
inline std::atomic<bool> armed{false};
inline std::atomic<unsigned> gateCalls{0};
inline std::atomic<unsigned> passes{0};
inline std::atomic<unsigned> builderCalls{0};
inline std::atomic<unsigned> missingGeometry{0};
inline std::atomic<unsigned> geometryRecords{0};
inline std::atomic<unsigned> candidates{0};
inline uintptr_t base = 0;
inline thread_local bool debugPass = false;

inline void Begin(FH2Context* c, void*) {
    if (!armed.load(std::memory_order_acquire)) return;
    gateCalls.fetch_add(1, std::memory_order_relaxed);
    TrackLive::MapState map;
    std::string error;
    debugPass = TrackLive::CaptureMap(base, map, error) && map.Settled() && (map.current == 542 || map.current >= 10000);
    if (debugPass) {
        // The next native instruction reads exactly one flag byte.
        // RAX is overwritten on both branches before its next use.
        static const unsigned char enabled = 1;
        c->rax = reinterpret_cast<uintptr_t>(&enabled) - 0x3136;
        passes.fetch_add(1, std::memory_order_relaxed);
    }
}
inline void IncludeSurface(FH2Context* c, void*) {
    if (!armed.load(std::memory_order_acquire) || !debugPass) return;
    // Only the debug geometry builder uses these two filter sites. Both
    // counting and filling must see the same eligible surface set.
    c->rax |= 1;
}
inline void ObserveGeometry(FH2Context* c, void*) {
    if (!armed.load(std::memory_order_acquire) || !debugPass) return;
    builderCalls.fetch_add(1, std::memory_order_relaxed);
    unsigned records = 0;
    if (!c->rax || !TrackOwnership::Read(c->rax, &records, sizeof records))
        missingGeometry.fetch_add(1, std::memory_order_relaxed);
    geometryRecords.store(records, std::memory_order_relaxed);
}
inline void Report(FH2Context* c, void*) {
    if (armed.load(std::memory_order_acquire) && debugPass)
        candidates.store(static_cast<unsigned>(c->rdi) / 3, std::memory_order_relaxed);
}
inline void ReportActivity(const FH2ModApi* api, FH2Mod* mod, int track) {
    if (!armed.load(std::memory_order_acquire)) return;
    static int lastTrack = -1;
    static ULONGLONG next = 0;
    const auto now = GetTickCount64();
    if (track == lastTrack && now < next) return;
    lastTrack = track;
    next = now + 15000;
    const std::string message = "native 3D collision debug: track=" + std::to_string(track) +
        " gate calls=" + std::to_string(gateCalls.load()) +
        " enabled passes=" + std::to_string(passes.load()) +
        " builder calls=" + std::to_string(builderCalls.load()) +
        " missing lists=" + std::to_string(missingGeometry.load()) +
        " last list records=" + std::to_string(geometryRecords.load()) +
        " candidate triangles=" + std::to_string(candidates.load());
    api->log(mod, message.c_str());
}

inline void Install(const FH2ModApi* platform, FH2Mod* owner, uintptr_t image) {
    if (!platform->azimuth_dir || !platform->hook_instruction || !platform->enable_hooks) return;
    const std::wstring path = std::wstring(platform->azimuth_dir) + LR"(\fh2-mods\TrackLoader.ini)";
    if (GetPrivateProfileIntW(L"Debug", L"RenderCollisionMesh", 0, path.c_str()) != 1) return;
    struct Site { uintptr_t rva; unsigned char bytes[5]; FH2InstructionFn fn; };
    const Site sites[] = {
        {0x2e8e45, {0x80,0xb8,0x36,0x31,0x00}, Begin},
        {0xfa2cae, {0x48,0x85,0xc0,0x0f,0x84}, ObserveGeometry},
        {0xfa2cfa, {0x84,0xc0,0x74,0x03,0x83}, IncludeSurface},
        {0xfa2e5c, {0x84,0xc0,0x0f,0x84,0xe0}, IncludeSurface},
        {0xfa2d08, {0xb9,0x18,0x00,0x00,0x00}, Report},
    };
    for (const auto& site : sites) {
        unsigned char bytes[sizeof site.bytes] = {};
        if (!TrackOwnership::Read(image + site.rva, bytes, sizeof bytes) ||
            memcmp(bytes, site.bytes, sizeof bytes)) {
            platform->log(owner, "native 3D collision debug unavailable for this game build");
            return;
        }
    }
    for (const auto& site : sites) {
        if (!platform->hook_instruction(owner, "TrackLoader native 3D collision debug",
                reinterpret_cast<void*>(image + site.rva), site.fn, nullptr)) {
            platform->log(owner, "native 3D collision debug hook registration failed");
            return;
        }
    }
    base = image;
    armed.store(true, std::memory_order_release);
    platform->log(owner, "native 3D collision debug registered for settled mainland and custom tracks");
}
}
