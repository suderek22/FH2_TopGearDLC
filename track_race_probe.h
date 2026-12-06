#pragma once
#include "track_live.h"
#include <atomic>
#include <mutex>
#include <cstdio>
#include <intrin.h>
#include <vector>

namespace TrackRaceProbe {
inline const FH2ModApi* api = nullptr;
inline FH2Mod* mod = nullptr;
inline uintptr_t base = 0;
inline bool enabled = false;
inline std::atomic<bool> active{false};
inline thread_local bool preparing = false;
inline std::mutex mutex;
inline unsigned attempt = 0, nameLines = 0, waitLines = 0, fileLines = 0, flowLines = 0;
inline unsigned parseLines = 0, rewardLines = 0;
inline unsigned substitutions = 0, otherNames = 0, reservedMisses = 0;
inline ULONGLONG nextHeartbeat = 0, nextWait = 0, armedAt = 0;
inline std::string lastWait = "not observed", lastFlow = "not observed";
inline uintptr_t lastComponent = 0;
inline int lastReady = -2;
inline unsigned short (*originalTable)(void*, unsigned) = nullptr;

inline void Log(const std::string& text) {
    api->log(mod, ("race probe: " + text).c_str());
}
inline bool OnDunsfold() {
    TrackLive::MapState map;
    std::string error;
    return base && TrackLive::CaptureMap(base, map, error) && map.current == 10000;
}
inline std::string Address(uintptr_t value) {
    char text[40];
    if (value >= base && value - base < 0x3937000)
        snprintf(text, sizeof text, "game+0x%llx", static_cast<unsigned long long>(value - base));
    else
        snprintf(text, sizeof text, "0x%llx", static_cast<unsigned long long>(value));
    return text;
}
inline bool Text(uintptr_t address, std::string& output) {
    char text[256] = {};
    for (size_t i = 0; i < sizeof text; ++i) {
        if (!TrackOwnership::Read(address + i, text + i, 1)) return false;
        if (!text[i]) {
            output.assign(text, i);
            return true;
        }
        if (static_cast<unsigned char>(text[i]) < 32 || static_cast<unsigned char>(text[i]) > 126)
            return false;
    }
    return false;
}
inline std::string String(uintptr_t object) {
    uint64_t length = 0, capacity = 0;
    uintptr_t text = object;
    std::string output;
    if (!object || !TrackOwnership::Read(object + 0x10, &length, sizeof length) ||
        !TrackOwnership::Read(object + 0x18, &capacity, sizeof capacity) ||
        length > 255 || capacity < length || capacity > 4096 ||
        (capacity >= 16 && !TrackOwnership::Pointer(object, text)) ||
        !Text(text, output) || output.size() != length)
        return "<unreadable>";
    return output;
}
inline void BeginSetup() {
    if (!enabled) return;
    std::lock_guard<std::mutex> lock(mutex);
    active.store(true);
    ++attempt;
    nameLines = waitLines = fileLines = flowLines = 0;
    parseLines = rewardLines = 0;
    substitutions = otherNames = reservedMisses = 0;
    nextHeartbeat = nextWait = 0;
    armedAt = GetTickCount64();
    lastWait = lastFlow = "not observed";
    lastComponent = 0;
    lastReady = -2;
}
class Preparation {
    bool previous;
public:
    explicit Preparation(bool target) : previous(preparing) { preparing = enabled && target; }
    ~Preparation() { preparing = previous; }
};
inline void Name(unsigned short table, unsigned short expected, unsigned key,
                 bool replaced, const wchar_t* result) {
    if (!enabled) return;
    if (key != 0xfffe && (!active.load() || table != expected || expected == 0xffff)) return;
    wchar_t first = 0;
    const bool readable = result &&
        TrackOwnership::Read(reinterpret_cast<uintptr_t>(result), &first, sizeof first);
    std::lock_guard<std::mutex> lock(mutex);
    if (replaced) ++substitutions;
    else if (key == 0xfffe) ++reservedMisses;
    else ++otherNames;
    if (nameLines++ >= 48) return;
    char text[180];
    snprintf(text, sizeof text,
        "name attempt=%u table=%04x AIPlayers_index=%04x key=%08x substituted=%u result=%s",
        attempt, table, expected, key, replaced,
        !readable ? "unreadable/null" : first ? "nonempty" : "empty");
    Log(text);
}
inline unsigned short Table(void* manager, unsigned id) {
    const auto caller = reinterpret_cast<uintptr_t>(_ReturnAddress());
    const auto result = originalTable(manager, id);
    if (caller >= base && caller - base < 0x3937000 &&
        (id >> 16) == 0x801d && (active.load() || id == 0x801dfffe)) {
        std::lock_guard<std::mutex> lock(mutex);
        if (nameLines++ < 48) {
            char text[128];
            snprintf(text, sizeof text, "name reference attempt=%u id=%08x index=%04x",
                attempt, id, result);
            Log(text);
        }
    }
    return result;
}
inline void Participant(FH2Context* context, void*) {
    if (!context || !preparing) return;
    std::lock_guard<std::mutex> lock(mutex);
    Log("participant factory attempt=" + std::to_string(attempt) +
        " AIPlayerId=" + std::to_string(static_cast<int>(context->r8)));
}
inline void Participants(uintptr_t begin, uintptr_t end) {
    if (!preparing || end < begin || (end - begin) % 16 || (end - begin) / 16 > 12) return;
    for (uintptr_t entry = begin; entry < end; entry += 16) {
        uintptr_t player = 0, vtable = 0;
        int car = 0, colour = 0;
        if (!TrackOwnership::Pointer(entry, player) ||
            !TrackOwnership::Read(player, &vtable, sizeof vtable) ||
            !TrackOwnership::Read(entry + 8, &car, sizeof car) ||
            !TrackOwnership::Read(entry + 12, &colour, sizeof colour)) {
            Log("error: participant record unreadable");
            return;
        }
        Log("participant record slot=" + std::to_string((entry - begin) / 16) +
            " vtable=" + Address(vtable) + " CarId=" + std::to_string(car) +
            " ColourId=" + std::to_string(colour));
    }
}
inline void Rewards(FH2Context* context, void* user) {
    if (!context || !active.load() || !OnDunsfold()) return;
    std::lock_guard<std::mutex> lock(mutex);
    if (rewardLines >= 64) return;
    if (!user) {
        int type = -1;
        ++rewardLines;
        if (!context->rbp || !TrackOwnership::Read(context->rbp + 0x48, &type, sizeof type))
            Log("error: rewards selector career event type unreadable");
        else
            Log("rewards selector attempt=" + std::to_string(attempt) +
                " native_event_type=" + std::to_string(type));
    } else if (user == reinterpret_cast<void*>(1)) {
        uintptr_t caller = 0;
        if (!TrackOwnership::Read(context->rsp + 0x28, &caller, sizeof caller)) {
            ++rewardLines;
            Log("error: championship comparison caller unreadable");
            return;
        }
        if (caller != base + 0x89df72) return;
        ++rewardLines;
        const int completed = static_cast<int>(context->rbx & 0xffffffff);
        const int required = static_cast<int>(context->rax & 0xffffffff);
        Log("championship comparison attempt=" + std::to_string(attempt) +
            " progress_count=" + std::to_string(completed) +
            " required_count=" + std::to_string(required) +
            " complete=" + std::to_string(completed >= required));
    } else {
        ++rewardLines;
        Log("championship decision attempt=" + std::to_string(attempt) +
            " complete=" + std::to_string(context->rax & 0xff) +
            " progress_object=" + Address(context->rbp));
    }
}
inline std::string Cinematic(uintptr_t component) {
    if (!component) return "component=null";
    uintptr_t vtable = 0, resource = 0, scene = 0, zoneBegin = 0, zoneEnd = 0;
    int load = -1;
    unsigned char stages[2] = {}, loaded = 0;
    if (!TrackOwnership::Read(component, &vtable, sizeof vtable) || vtable != base + 0x2c8f538 ||
        !TrackOwnership::Read(component + 0x314, &load, sizeof load) ||
        !TrackOwnership::Read(component + 0x300, &resource, sizeof resource))
        return "component layout unreadable/unsupported";
    std::string text = "file=" + String(component + 0x338) + " load_state=" + std::to_string(load);
    if (!resource) return text + " resource=null";
    if (!TrackOwnership::Read(resource + 0x34, stages, sizeof stages) ||
        !TrackOwnership::Read(resource + 0xb0, &loaded, sizeof loaded) ||
        !TrackOwnership::Read(resource + 0xa8, &scene, sizeof scene))
        return text + " resource unreadable";
    text += " resource_stages=" + std::to_string(stages[0]) + "," +
        std::to_string(stages[1]) + " scene_loaded=" + std::to_string(loaded);
    if (!scene) return text + " scene=null";
    if (!TrackOwnership::Read(scene + 0x110, &zoneBegin, sizeof zoneBegin) ||
        !TrackOwnership::Read(scene + 0x118, &zoneEnd, sizeof zoneEnd) ||
        zoneEnd < zoneBegin || (zoneEnd - zoneBegin) % 4 || (zoneEnd - zoneBegin) / 4 > 64)
        return text + " zones unreadable/unsupported";
    text += " requested_zones=[";
    for (uintptr_t entry = zoneBegin; entry < zoneEnd; entry += 4) {
        unsigned zone = 0;
        if (!TrackOwnership::Read(entry, &zone, sizeof zone))
            return text + "<unreadable>]";
        text += (entry == zoneBegin ? "" : ",") + std::to_string(zone);
    }
    return text + "]";
}
inline void Wait(FH2Context* context, void* user) {
    if (!context || !active.load() || (!user && context->rcx)) return;
    std::lock_guard<std::mutex> lock(mutex);
    uintptr_t component = context->rcx;
    const auto now = GetTickCount64();
    const int ready = user ? static_cast<int>(context->rax & 0xff) : -1;
    if (user && !TrackOwnership::Read(context->rsp + 0x28, &component, sizeof component)) {
        if (waitLines++ < 120) Log("error: cinematic wait component readback failed");
        return;
    }
    if (component == lastComponent && ready == lastReady && now < nextWait) return;
    if (!OnDunsfold()) return;
    lastComponent = component;
    lastReady = ready;
    const std::string text = "cinematic wait " + Cinematic(component) +
        (user ? " ready=" + std::to_string(context->rax & 0xff) : "");
    lastWait = text;
    nextWait = now + 5000;
    if (waitLines++ < 120) Log(text);
}
inline void File(FH2Context* context, void*) {
    if (!context || !active.load() || !OnDunsfold()) return;
    const auto filename = String(context->rsi);
    std::string lower = filename;
    for (char& c : lower) if (c >= 'A' && c <= 'Z') c += 'a' - 'A';
    if (filename != "<unreadable>" && lower.find("cinematics") == std::string::npos) return;
    std::lock_guard<std::mutex> lock(mutex);
    if (fileLines++ < 48)
        Log(filename == "<unreadable>" ? "error: cinematic file existence input unreadable" :
            "cinematic native exists=" + std::to_string(context->rax & 0xff) + " file=" + filename);
}
inline void Flow(const char* flow, bool accepted) {
    if (!active.load() || !OnDunsfold()) return;
    std::string text;
    if (!flow || !Text(reinterpret_cast<uintptr_t>(flow), text)) {
        Log("error: native flow name unreadable");
        return;
    }
    std::lock_guard<std::mutex> lock(mutex);
    lastFlow = text;
    if (flowLines++ < 400) Log("flow=" + text + " accepted=" + std::to_string(accepted));
}
inline void Parse(const char* filename, void* output) {
    if (!active.load() || !OnDunsfold()) return;
    std::lock_guard<std::mutex> lock(mutex);
    if (parseLines++ >= 120) return;
    uintptr_t shared[2] = {};
    std::string name;
    if (!filename || !Text(reinterpret_cast<uintptr_t>(filename), name) ||
        !TrackOwnership::Read(reinterpret_cast<uintptr_t>(output), shared, sizeof shared))
        Log("error: entity parse output/name unreadable");
    else
        Log("entity parse file=" + name + " object=" + Address(shared[0]) +
            " control=" + Address(shared[1]));
}
inline void Tick(bool gameplayReady) {
    if (!active.load()) return;
    std::lock_guard<std::mutex> lock(mutex);
    const auto now = GetTickCount64();
    if (now < nextHeartbeat) return;
    nextHeartbeat = now + 5000;
    if (now - armedAt > 600000) {
        active.store(false);
        Log("ten-minute diagnostic window expired; repeat sign-up to rearm");
        return;
    }
    TrackLive::MapState map;
    std::string error;
    if (!TrackLive::CaptureMap(base, map, error)) {
        Log("error: heartbeat map unavailable: " + error);
        return;
    }
    if (map.current != 10000 && map.target != 10000) {
        active.store(false);
        Log("leaving Dunsfold; probe disarmed");
        return;
    }
    Log("heartbeat attempt=" + std::to_string(attempt) + " elapsed_ms=" +
        std::to_string(now - armedAt) + " gameplay_ready=" + std::to_string(gameplayReady) +
        " names_substituted=" + std::to_string(substitutions) +
        " other_AI_names=" + std::to_string(otherNames) +
        " reserved_name_misses=" + std::to_string(reservedMisses) +
        " last_flow=" + lastFlow + " last_wait={" + lastWait + "} " + TrackLive::DescribeLoad(base));
}
inline void Install(const FH2ModApi* platform, FH2Mod* owner, uintptr_t image) {
    if (!enabled) return;
    api = platform; mod = owner; base = image;
    struct Site {
        uintptr_t rva;
        const char* name;
        std::vector<unsigned char> bytes;
        FH2InstructionFn callback;
        void* user = nullptr;
    };
    const Site sites[] = {
        {0x46f202, "Race probe selected AI identity", {0x41,0xff,0x52,0x08,0x48,0x8b,0x18}, Participant},
        {0x978d3f, "Race probe cinematic wait reference", {0x48,0x85,0xc9,0x74,0x19}, Wait},
        {0x978d49, "Race probe cinematic wait readiness", {0x84,0xc0,0x74,0x10}, Wait, reinterpret_cast<void*>(1)},
        {0x173f4c3, "Race probe cinematic native file existence", {0x84,0xc0,0x74,0x51}, File},
        {0x93f2a5, "Race probe rewards career event type", {0x8b,0x4d,0x48,0x85,0xc9,0x74,0x31}, Rewards},
        {0x3a5bc3, "Race probe championship completion counts",
            {0x3b,0xd8,0x48,0x8b,0x5c,0x24,0x30}, Rewards, reinterpret_cast<void*>(1)},
        {0x89df72, "Race probe championship completion decision",
            {0x84,0xc0,0x48,0x8d,0x57,0x28,0x75,0x04}, Rewards, reinterpret_cast<void*>(2)},
    };
    for (const auto& site : sites) {
        unsigned char actual[16] = {};
        if (!TrackOwnership::Read(base + site.rva, actual, site.bytes.size()) ||
            memcmp(actual, site.bytes.data(), site.bytes.size()))
            Log("error: signature mismatch: " + std::string(site.name));
        else if (!api->hook_instruction(mod, site.name, reinterpret_cast<void*>(base + site.rva),
                                        site.callback, site.user))
            Log("error: hook refused: " + std::string(site.name));
    }
    const unsigned char table[] = {0x4c,0x8b,0x49,0x60,0xc1,0xea,0x10,0x49,0x8b,0x41,0x08};
    unsigned char actual[sizeof table] = {};
    void* original = nullptr;
    if (!TrackOwnership::Read(base + 0x123d830, actual, sizeof actual) ||
        memcmp(actual, table, sizeof actual))
        Log("error: AI string reference signature mismatch");
    else if (api->hook_function(mod, "Race probe AI string reference",
            reinterpret_cast<void*>(base + 0x123d830), reinterpret_cast<void*>(&Table), &original) && original)
        originalTable = reinterpret_cast<unsigned short(*)(void*, unsigned)>(original);
    else Log("error: AI string reference hook refused");
    Log("player probe enabled; native race progression and save protection unchanged");
}
}
