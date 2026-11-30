#pragma once

#include "track_player.h"
#include "track_diag.h"
#include <atomic>
#include <map>

namespace TrackGarageTrace {
struct Registration {
    int environment;
    std::string media;
};
inline std::map<int, Registration> registrations;
inline std::atomic<ULONGLONG> until{0};
inline const FH2ModApi* api = nullptr;
inline FH2Mod* mod = nullptr;
inline uintptr_t base = 0;
inline bool sampleOffRouteResets = false;

inline std::string Track(int id) {
    auto found = registrations.find(id);
    std::string detail = std::to_string(id);
    if (found != registrations.end())
        detail += " registered_environment=" + std::to_string(found->second.environment) +
                  " media=" + found->second.media;
    return detail;
}
inline bool Active() { return GetTickCount64() < until.load(); }
inline void Arm() { until.store(GetTickCount64() + 90000); }
inline void Event(const std::string& event) {
    TrackLive::MapState map;
    std::string error;
    std::string line = "garage trace: " + event;
    if (TrackLive::CaptureMap(base, map, error))
        line += " | simulation track=" + Track(map.current) + " target=" + std::to_string(map.target) +
                " pending_job=" + std::to_string(map.pendingJob);
    else
        line += " | " + error;
    api->log(mod, line.c_str());
}
inline std::string XYZ(const float* p) {
    char text[96];
    snprintf(text, sizeof text, "(%.3f, %.3f, %.3f)", p[0], p[1], p[2]);
    return text;
}
inline void Sample(const TrackPlayer::Owners& owners) {
    if (!Active()) return;
    static thread_local ULONGLONG next = 0;
    const auto now = GetTickCount64();
    if (now < next) return;
    next = now + 2000;
    TrackLive::CarState car;
    std::string error;
    if (owners.ObserveCar(car, error))
        Event("live player car xyz=" + XYZ(car.pose.position) + " facing=" + XYZ(car.pose.facing));
    else
        Event("live player car unavailable: " + error);
}
inline void SampleOffRouteReset(const TrackPlayer::Owners& owners, const FH2ModApi* platform,
                                FH2Mod* handle, bool driving, int track) {
    static thread_local ULONGLONG previousTime = 0;
    static thread_local int previousTrack = 0;
    static thread_local TrackLive::CarState previous;
    if (!driving) {
        previousTime = 0;
        return;
    }
    const auto now = GetTickCount64();
    if (previousTime && now - previousTime < 100) return;
    TrackLive::CarState car;
    std::string error;
    if (!owners.ObserveCar(car, error)) {
        previousTime = 0;
        return;
    }
    if (previousTime && now - previousTime < 250 && previousTrack == track && previous.car == car.car) {
        const auto* from = previous.pose.position;
        const auto* to = car.pose.position;
        const float dx = to[0]-from[0], dy = to[1]-from[1], dz = to[2]-from[2];
        if (dx*dx + dy*dy + dz*dz > 8*8)
            platform->log(handle, ("off-route trace: track=" + std::to_string(track) +
                " abrupt pose change " + XYZ(from) + " -> " + XYZ(to)).c_str());
    }
    previous = car;
    previousTime = now;
    previousTrack = track;
}
inline void Bind(FH2Context*, void*) {
    Arm();
    Event("bind UI car from player");
}
inline void Place(FH2Context* ctx, void*) {
    if (!Active()) return;
    const auto table = TrackDiag::Value<uintptr_t>(ctx->rcx);
    if (table == base + 0x2d16d48) Event("place UI car at locator");
    if (table == base + 0x2d16c80) Event("place player car at locator");
}
inline void Position(FH2Context* ctx, void*) {
    if (TrackDiag::Value<uintptr_t>(ctx->rdi) != base + TrackLive::CarVtable) return;
    TrackLive::MapState map;
    std::string error;
    const bool custom = sampleOffRouteResets && TrackLive::CaptureMap(base, map, error) &&
        map.Settled() && map.current >= 10000;
    if (!Active() && !custom) return;
    static thread_local ULONGLONG next = 0;
    const auto now = GetTickCount64();
    if (now < next) return;
    next = now + 100;
    float p[3];
    if (TrackOwnership::Read(ctx->rsi, p, sizeof p)) {
        auto caller = TrackDiag::Value<uintptr_t>(ctx->rsp + 0x68);
        if (caller == base + 0xf7140f)
            caller = TrackDiag::Value<uintptr_t>(ctx->rsp + 0xa8);
        char location[40] = {};
        if (caller > base && caller-base < 0x3937000)
            snprintf(location, sizeof location, " caller=game+0x%llx",
                     static_cast<unsigned long long>(caller-base));
        Event("apply car transform xyz=" + XYZ(p) + location);
    }
}
inline void RenderMode(FH2Context* ctx, void*) {
    if (Active()) Event("dynamic render mode=" +
        std::to_string(TrackDiag::Value<int>(ctx->rax)));
}
inline void Route(FH2Context* ctx, void*) {
    char method[32] = {};
    if (!TrackOwnership::Read(ctx->r9, method, sizeof method - 1) ||
        strcmp(method, "ApplyRouteChange")) return;
    Arm();
    Event("route presentation component ApplyRouteChange");
}
inline void Step(FH2Context*, void* user) {
    if (Active()) Event(static_cast<const char*>(user));
}
inline void Homespace(FH2Context* ctx, void*) {
    const int track = static_cast<int>(ctx->rdx);
    if (Active() || track == 310) Arm();
    const auto caller = TrackDiag::Value<uintptr_t>(ctx->rbp + sizeof(uintptr_t));
    char location[32] = {};
    if (caller > base && caller - base < 0x3937000)
        snprintf(location, sizeof location, " caller=game+0x%llx",
                 static_cast<unsigned long long>(caller - base));
    Event("homespace requested track=" + Track(track) + location);
}
inline void Install(const FH2ModApi* platform, FH2Mod* handle, uintptr_t image) {
    api = platform;
    mod = handle;
    base = image;
    const struct Site {
        uintptr_t rva;
        unsigned char code[5];
        const char* name;
        FH2InstructionFn notify;
    } sites[] = {
        {0x8bc3cf, {0xe8,0x6c,0xf0,0x91,0xff}, "bind UI car", Bind},
        {0x8e9c25, {0x48,0x8b,0xf1,0xe8,0xd3}, "place car at locator", Place},
        {0xf71455, {0xff,0x50,0x78,0x48,0x8b}, "apply car transform", Position},
        {0x93d102, {0x45,0x33,0xc0,0x8b,0x10}, "switch dynamic render mode", RenderMode},
        {0x87bb03, {0xe8,0x28,0x28,0xc8,0xff}, "apply route presentation", Route},
        {0x87b989, {0xe8,0xa2,0x29,0xc8,0xff}, "apply route presentation in current group", Route},
        {0x976a1c, {0x48,0x8d,0x54,0x24,0x28}, "play cutscene", Step},
        {0x864ea2, {0x48,0x8d,0x54,0x24,0x28}, "activate UI camera", Step},
        {0xb5ac13, {0x8b,0xda,0x48,0x8b,0xf9}, "request homespace", Homespace},
        {0x93c2d9, {0x48,0x8b,0x0d,0xa0,0x82}, "show homespace", Step},
        {0x93c2b9, {0x48,0x8b,0x0d,0xc0,0x82}, "show game world", Step},
        {0x946a09, {0xe8,0x92,0xef,0x94,0xff}, "unload homespace", Step},
    };
    for (const auto& site : sites) {
        unsigned char actual[sizeof site.code] = {};
        const std::string label = std::string("Garage trace ") + site.name;
        if (TrackOwnership::Read(base + site.rva, actual, sizeof actual) &&
            !memcmp(actual, site.code, sizeof actual)) {
            const auto hook = api->hook_instruction(mod, label.c_str(), reinterpret_cast<void*>(base + site.rva),
                site.notify, const_cast<char*>(site.name));
            if (hook && api->enable_hooks(mod, hook)) continue;
        }
        api->log(mod, (label + " unavailable").c_str());
    }
}
}
