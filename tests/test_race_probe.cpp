#include "..\track_race_probe.h"
#include <cassert>
#include <algorithm>
#include <map>

static std::vector<std::string> messages;
static std::map<uintptr_t, std::pair<FH2InstructionFn, void*>> callbacks;
static bool refuse;
static void Log(FH2Mod*, const char* text) { messages.emplace_back(text); }
static FH2Hook* Instruction(FH2Mod*, const char*, void* target, FH2InstructionFn callback, void* user) {
    if (refuse) return nullptr;
    callbacks.emplace(reinterpret_cast<uintptr_t>(target), std::make_pair(callback, user));
    return reinterpret_cast<FH2Hook*>(1);
}
static FH2Hook* Function(FH2Mod*, const char*, void*, void*, void**) { return nullptr; }
static bool Has(const char* text) {
    return std::any_of(messages.begin(), messages.end(),
        [text](const std::string& line) { return line.find(text) != std::string::npos; });
}
static void Put(uintptr_t object, size_t offset, uintptr_t value) {
    memcpy(reinterpret_cast<void*>(object + offset), &value, sizeof value);
}
static void NativeString(uintptr_t object, const char* text) {
    Put(object, 0, reinterpret_cast<uintptr_t>(text));
    Put(object, 0x10, strlen(text));
    Put(object, 0x18, 256);
}
int main() {
    auto image = static_cast<unsigned char*>(VirtualAlloc(nullptr, 0x365b000,
        MEM_COMMIT | MEM_RESERVE, PAGE_READWRITE));
    assert(image);
    const auto base = reinterpret_cast<uintptr_t>(image);
    FH2ModApi api = {};
    api.log = Log;
    api.hook_instruction = Instruction;
    api.hook_function = Function;
    auto mod = reinterpret_cast<FH2Mod*>(1);
    TrackRaceProbe::Install(&api, mod, base);
    TrackRaceProbe::BeginSetup();
    TrackRaceProbe::Name(7, 7, 0xfffe, true, L"Stig");
    assert(callbacks.empty() && messages.empty() && !TrackRaceProbe::active.load());
    TrackRaceProbe::enabled = true;
    TrackRaceProbe::Install(&api, mod, base);
    assert(callbacks.empty() && Has("signature mismatch"));
    const std::pair<uintptr_t, std::vector<unsigned char>> sites[] = {
        {0x46f202, {0x41,0xff,0x52,0x08,0x48,0x8b,0x18}},
        {0x978d3f, {0x48,0x85,0xc9,0x74,0x19}},
        {0x978d49, {0x84,0xc0,0x74,0x10}},
        {0x173f4c3, {0x84,0xc0,0x74,0x51}},
        {0x93f2a5, {0x8b,0x4d,0x48,0x85,0xc9,0x74,0x31}},
        {0x3a5bc3, {0x3b,0xd8,0x48,0x8b,0x5c,0x24,0x30}},
        {0x89df72, {0x84,0xc0,0x48,0x8d,0x57,0x28,0x75,0x04}},
    };
    for (const auto& site : sites)
        memcpy(image + site.first, site.second.data(), site.second.size());
    refuse = true;
    TrackRaceProbe::Install(&api, mod, base);
    assert(callbacks.empty() && Has("hook refused"));
    refuse = false;
    TrackRaceProbe::Install(&api, mod, base);
    assert(callbacks.size() == 7);
    alignas(8) unsigned char manager[0x20] = {}, component[0x398] = {}, resource[0xc0] = {}, scene[0x120] = {};
    Put(base, TrackLive::TrackManager, reinterpret_cast<uintptr_t>(manager));
    int world = 10000;
    memcpy(manager + 8, &world, sizeof world);
    memcpy(manager + 12, &world, sizeof world);
    const auto owner = reinterpret_cast<uintptr_t>(component);
    Put(owner, 0, base + 0x2c8f538);
    Put(owner, 0x300, reinterpret_cast<uintptr_t>(resource));
    int load = 4;
    memcpy(component + 0x314, &load, sizeof load);
    NativeString(owner + 0x338,
        "game:\\media\\Cinematics\\Global\\RouteSpecific\\5075\\PostRace_Rewards_Complete_01.xml");
    resource[0x34] = resource[0x35] = 4;
    resource[0xb0] = 1;
    Put(reinterpret_cast<uintptr_t>(resource), 0xa8, reinterpret_cast<uintptr_t>(scene));
    unsigned zone = 10065;
    Put(reinterpret_cast<uintptr_t>(scene), 0x110, reinterpret_cast<uintptr_t>(&zone));
    Put(reinterpret_cast<uintptr_t>(scene), 0x118, reinterpret_cast<uintptr_t>(&zone) + 4);
    uintptr_t stack[8] = {};
    stack[5] = owner;
    FH2Context context = {};
    context.rsp = reinterpret_cast<uintptr_t>(stack);
    const auto Invoke = [&](uintptr_t rva) {
        const auto before = context;
        auto callback = callbacks.at(base + rva);
        callback.first(&context, callback.second);
        assert(!memcmp(&context, &before, sizeof context));
    };
    Invoke(0x978d49);
    assert(!Has("cinematic wait file="));
    TrackRaceProbe::BeginSetup();
    Invoke(0x978d49);
    assert(Has("requested_zones=[10065] ready=0"));
    const auto count = messages.size();
    for (unsigned i = 0; i < 100; ++i) Invoke(0x978d49);
    assert(messages.size() == count);
    alignas(8) unsigned char event[0x50] = {};
    context.rbp = reinterpret_cast<uintptr_t>(event);
    Invoke(0x93f2a5);
    assert(Has("native_event_type=0"));
    stack[5] = base + 0x89df72;
    context.rbx = 0;
    context.rax = 0;
    Invoke(0x3a5bc3);
    assert(Has("progress_count=0 required_count=0 complete=1"));
    context.rbx = 3;
    context.rax = 4;
    Invoke(0x3a5bc3);
    assert(Has("progress_count=3 required_count=4 complete=0"));
    context.rbx = 4;
    Invoke(0x3a5bc3);
    assert(Has("progress_count=4 required_count=4 complete=1"));
    context.rax = 0;
    Invoke(0x89df72);
    assert(Has("championship decision attempt=1 complete=0"));
    context.rax = 1;
    Invoke(0x89df72);
    assert(Has("championship decision attempt=1 complete=1"));
    stack[5] = 0;
    const auto unrelated = messages.size();
    Invoke(0x3a5bc3);
    assert(messages.size() == unrelated);
    context.rbp = 0;
    Invoke(0x93f2a5);
    assert(Has("career event type unreadable"));
    TrackRaceProbe::rewardLines = 64;
    const auto bounded = messages.size();
    Invoke(0x89df72);
    assert(messages.size() == bounded);
    stack[5] = owner;
    context.rax = 1;
    Invoke(0x978d49);
    assert(Has("ready=1"));
    context.rcx = 0;
    Invoke(0x978d3f);
    assert(Has("component=null"));
    Put(reinterpret_cast<uintptr_t>(scene), 0x118, reinterpret_cast<uintptr_t>(&zone));
    TrackRaceProbe::nextWait = 0;
    Invoke(0x978d49);
    assert(Has("requested_zones=[]"));
    context.rsi = owner + 0x338;
    context.rax = 0;
    Invoke(0x173f4c3);
    assert(Has("cinematic native exists=0 file=game:"));
    context.rax = 1;
    Invoke(0x173f4c3);
    assert(Has("cinematic native exists=1 file=game:"));
    TrackRaceProbe::Name(7, 7, 0xfffe, true, L"Stig");
    TrackRaceProbe::Name(8, 7, 0xfffe, false, L"");
    TrackRaceProbe::Name(7, 7, 0x290b, false, L"not logged");
    assert(TrackRaceProbe::substitutions == 1 && TrackRaceProbe::reservedMisses == 1 &&
        TrackRaceProbe::otherNames == 1);
    assert(Has("substituted=0 result=empty") && !Has("not logged"));
    TrackRaceProbe::BeginSetup();
    assert(TrackRaceProbe::substitutions == 0 && TrackRaceProbe::reservedMisses == 0 &&
        TrackRaceProbe::rewardLines == 0);
    manager[0x14] = 1;
    TrackRaceProbe::Tick(false);
    assert(TrackRaceProbe::active.load() && Has("gameplay_ready=0"));
    manager[0x14] = 0;
    context.r8 = 90750;
    const auto previous = messages.size();
    Invoke(0x46f202);
    assert(messages.size() == previous);
    {
        TrackRaceProbe::Preparation preparation(true);
        Invoke(0x46f202);
        assert(Has("AIPlayerId=90750"));
    }
    world = 542;
    memcpy(manager + 8, &world, sizeof world);
    memcpy(manager + 12, &world, sizeof world);
    const auto mainland = messages.size();
    Invoke(0x173f4c3);
    Invoke(0x89df72);
    assert(messages.size() == mainland);
    TrackRaceProbe::nextHeartbeat = 0;
    TrackRaceProbe::Tick(true);
    assert(!TrackRaceProbe::active.load() && Has("leaving Dunsfold"));
    assert(VirtualFree(image, 0, MEM_RELEASE));
    puts("Race probe: native inputs unchanged, blocked/ready/missing cinematic, file existence, names and scope passed");
}
