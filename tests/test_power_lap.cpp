#include "..\track_binding.h"
#include "..\track_media.h"
#include <cassert>
#include <cstdio>
#include <filesystem>
#include <fstream>

static uintptr_t image;
static void (*prepareHook)(void*, void*, void*);
static void (*titleHook)(void*, void*);
static const wchar_t* (*nameHook)(void*, unsigned short, unsigned);
static unsigned nameLookups, namePasses;
static unsigned short nameTable = 7;
static void* assignedTitle;
static unsigned titleLookups, titleConversions, titleReleases;
static bool missingTitle, failedConversion;
alignas(8) static unsigned char uiTitle[32];
static unsigned preparations;
static bool rejectHook, expectCounts, changeNativeCount;
static unsigned char expectedOpponents = 1;
static std::vector<std::string> messages;
struct ParticipantRecord { uintptr_t player; int car, colour; };
static uintptr_t participantVtable;
static ParticipantRecord participant{reinterpret_cast<uintptr_t>(&participantVtable), 1490, 0};
static const std::string& LastMessage(const char* contains) {
    for (auto it = messages.rbegin(); it != messages.rend(); ++it)
        if (it->find(contains) != std::string::npos) return *it;
    assert(false);
    return messages.back();
}

static void Log(FH2Mod*, const char* text) { messages.emplace_back(text); }
static void Prepare(void* component, void* event, void* options) {
    assert(event == reinterpret_cast<void*>(2));
    ++preparations;
    auto bytes = static_cast<unsigned char*>(options);
    if (expectCounts) {
        const unsigned char total = static_cast<unsigned char>(expectedOpponents + 1);
        assert(bytes[0x228] == total && bytes[0x248] == expectedOpponents && bytes[0x268] == 1);
        assert(bytes[0x4770] <= expectedOpponents && bytes[0x378] == total);
        uintptr_t participants = reinterpret_cast<uintptr_t>(&participant);
        uintptr_t end = participants + 16 * expectedOpponents;
        memcpy(static_cast<unsigned char*>(component) + 0x1e0, &participants, sizeof participants);
        memcpy(static_cast<unsigned char*>(component) + 0x1e8, &end, sizeof end);
    }
    if (changeNativeCount) bytes[0x248] = 11;
}
static int Enable(FH2Mod*, FH2Hook*) { return 1; }
static int Disable(FH2Mod*, FH2Hook*) { return 1; }
static void SetTitle(void* model, void* title) {
    assert(model == reinterpret_cast<void*>(3));
    assignedTitle = title;
    if (title == uiTitle)
        InterlockedIncrement(reinterpret_cast<volatile LONG*>(uiTitle + 0x10));
}
static void* LookupTitle(void** output, unsigned track) {
    assert(track == 10075);
    ++titleLookups;
    *output = missingTitle ? nullptr : reinterpret_cast<void*>(4);
    return output;
}
static void* ConvertTitle(void** output, void** localized) {
    assert(*localized == reinterpret_cast<void*>(4));
    ++titleConversions;
    *localized = nullptr;
    *reinterpret_cast<LONG*>(uiTitle + 0x10) = 1;
    *output = failedConversion ? nullptr : uiTitle;
    return output;
}
static void ReleaseTitle(void*) { ++titleReleases; }
static unsigned short FindNameTable(void* manager, unsigned id) {
    assert(manager == reinterpret_cast<void*>(6) && id == 0x801dfffe);
    ++nameLookups;
    return nameTable;
}
static const wchar_t* OriginalName(void*, unsigned short, unsigned) {
    ++namePasses;
    return L"original";
}
static FH2Hook* Function(FH2Mod*, const char*, void* target, void* detour, void** original) {
    if (reinterpret_cast<uintptr_t>(target) == image + 0x46e3f0) {
        if (rejectHook) return nullptr;
        prepareHook = reinterpret_cast<void(*)(void*, void*, void*)>(detour);
        *original = reinterpret_cast<void*>(&Prepare);
    } else if (reinterpret_cast<uintptr_t>(target) == image + 0xe6e7a0) {
        if (rejectHook) return nullptr;
        titleHook = reinterpret_cast<void(*)(void*, void*)>(detour);
        *original = reinterpret_cast<void*>(&SetTitle);
    } else if (reinterpret_cast<uintptr_t>(target) == image + 0x123d780) {
        if (rejectHook) return nullptr;
        nameHook = reinterpret_cast<const wchar_t*(*)(void*, unsigned short, unsigned)>(detour);
        *original = reinterpret_cast<void*>(&OriginalName);
    } else {
        *original = target;
    }
    return reinterpret_cast<FH2Hook*>(1);
}
static FH2Hook* Instruction(FH2Mod*, const char*, void*, FH2InstructionFn, void*) {
    return reinterpret_cast<FH2Hook*>(1);
}
static void BucketMaximum(void* bucket, unsigned char count) {
    static_cast<unsigned char*>(bucket)[0x18] = count;
}
static void Setter(uintptr_t rva, uint32_t offset) {
    unsigned char code[] = {0x88,0x91,0,0,0,0,0xc3};
    memcpy(code + 2, &offset, sizeof offset);
    memcpy(reinterpret_cast<void*>(image + rva), code, sizeof code);
}
static void Jump(uintptr_t rva, void* target) {
    unsigned char code[] = {0x48,0xb8,0,0,0,0,0,0,0,0,0xff,0xe0};
    memcpy(code + 2, &target, sizeof target);
    memcpy(reinterpret_cast<void*>(image + rva), code, sizeof code);
}

static void TestGlobalMediaPaths() {
    const char* paths[] = {
        "Cinematics\\Global\\RouteSpecific\\5075\\PostRace_Rewards_Championship_01.xml",
        "Cinematics\\Global\\RouteSpecific\\5075\\PostRace_Rewards_Complete_01.xml",
        "Cinematics\\Global\\RouteSpecific\\5075\\PreRace_Intro_Complete.xml",
        "Cinematics\\Global\\RouteSpecific\\5076\\PostRace_Rewards_Championship_01.xml",
        "Cinematics\\Global\\RouteSpecific\\5076\\PostRace_Rewards_Complete_01.xml",
        "Cinematics\\Global\\RouteSpecific\\5076\\PreRace_Intro_Complete.xml",
        "EntityModel\\entities_trackloadercps_postrace.xml",
        "OpenWorld\\TopGearCPS\\AITracks\\Route5075.owt",
        "OpenWorld\\TopGearCPS\\AITracks\\Route5076.owt"
    };
    for (const char* path : paths)
        assert(TrackMedia::MediaPath(path, "TopGearCPS"));
    assert(TrackMedia::MediaPath("tracks\\TopGearCPS\\ribbon_00\\AI.zip", "TopGearCPS"));
    assert(!TrackMedia::MediaPath("OpenWorld\\OtherTrack\\AITracks\\Route5075.owt", "TopGearCPS"));
    assert(!TrackMedia::MediaPath("OpenWorld\\TopGearCPS\\AITracks\\Route5077.owt", "TopGearCPS"));
    assert(!TrackMedia::MediaPath("Cinematics\\Global\\RouteSpecific\\5077\\PreRace_Intro_Complete.xml",
                                  "TopGearCPS"));
    assert(!TrackMedia::MediaPath(paths[0], "OtherTrack"));
    wchar_t temp[MAX_PATH], unique[MAX_PATH];
    assert(GetTempPathW(MAX_PATH, temp) && GetTempFileNameW(temp, L"tgr", 0, unique));
    assert(DeleteFileW(unique));
    const std::filesystem::path directory(unique);
    std::string catalog = "TLCPS-MEDIA-1\tTopGearCPS\n", error;
    for (const char* logical : {paths[0], "tracks\\TopGearCPS\\test.xml"}) {
        const auto path = directory / L"mediaoverride" / logical;
        std::filesystem::create_directories(path.parent_path());
        { std::ofstream file(path, std::ios::binary); file << "<Scene/>"; }
        TrackMedia::MappedFile file;
        std::string digest;
        assert(file.Open(path.wstring(), error) && TrackMedia::Sha256(file, digest, error));
        catalog += digest + "\t8\t" + logical + "\n";
    }
    const auto path = directory / L"media.catalog";
    { std::ofstream file(path, std::ios::binary); file << catalog; }
    std::string digest;
    {
        TrackMedia::MappedFile file;
        assert(file.Open(path.wstring(), error) && TrackMedia::Sha256(file, digest, error));
    }
    {
        TrackMedia::Package package;
        assert(package.Prepare(directory.wstring(), "TopGearCPS", digest, error));
        unsigned writes = 0;
        FH2ModApi api = {};
        api.set_file = [](FH2Mod* owner, const char* name, const void* data, size_t size) {
            assert(TrackMedia::MediaPath(name, "TopGearCPS") && size == 8 && !memcmp(data, "<Scene/>", 8));
            ++*reinterpret_cast<unsigned*>(owner);
            return 1;
        };
        api.clear_file = [](FH2Mod*, const char*) {};
        api.log = [](FH2Mod*, const char*) {};
        assert(package.Count() == 2 &&
            package.Publish(&api, reinterpret_cast<FH2Mod*>(&writes), error) && writes == 2);
        package.Release();
    }
    std::filesystem::remove_all(directory);
}

int main() {
    TestGlobalMediaPaths();
    auto memory = static_cast<unsigned char*>(VirtualAlloc(
        nullptr, 0x365ad78, MEM_COMMIT | MEM_RESERVE, PAGE_EXECUTE_READWRITE));
    assert(memory);
    image = reinterpret_cast<uintptr_t>(memory);
    const std::pair<uintptr_t, std::vector<unsigned char>> signatures[] = {
        {TrackJobs::ProfileConstructor, {0x48,0x8b,0xc4,0x48,0x89,0x48,0x08}},
        {TrackBinding::GroupParse, {0x48,0x8b,0xc4,0x48,0x89,0x50,0x10}},
        {TrackJobs::BeginSite, {0x4c,0x8b,0x64,0x24,0x30}},
        {TrackJobs::Completion, {0x48,0x83,0xec,0x28,0x48,0x83,0x79,0x20,0x00}},
        {TrackJobs::Submit, {0x48,0x8b,0xc4,0x4c,0x89,0x48,0x20}},
        {TrackBinding::MachineLaunch, {0x48,0x8b,0xc4,0x55,0x48,0x8d,0x68,0xa1}},
        {TrackBinding::MachineUpdate, {0x40,0x53,0x48,0x83,0xec,0x30}},
        {TrackBinding::SwapBegin, {0x40,0x57,0x48,0x83,0xec,0x70}},
        {TrackPose::RestoreBegin, {0x48,0x8b,0xc4,0x55,0x48,0x8d,0x68,0xb8}},
        {TrackBinding::MachineDestroy, {0x48,0x89,0x5c,0x24,0x08,0x57,0x48,0x83,0xec,0x20}},
        {TrackTarget::PreparationSite, {0x48,0x8b,0x0d,0x49,0x26,0xb7,0x02}},
        {TrackPose::FacingSite, {0xc5,0xf8,0x29,0x45,0xf0}},
        {TrackPose::PositionSite, {0xc5,0xf8,0x29,0x45,0xe0}},
        {TrackSave::MicroSaveBranch, {0x0f,0x84,0xcb,0x01,0x00,0x00}},
        {TrackSave::ProfileSaveBranch, {0x0f,0x84,0x6e,0x04,0x00,0x00}},
        {TrackSave::ProfileCleanupBranch, {0x74,0x3a,0xc6,0x81,0x90,0x08,0x00,0x00,0x00}},
        {TrackSave::DirectMicroSaveBranch, {0x0f,0x84,0x5d,0x03,0x00,0x00}},
        {0x46e3f0, {0x48,0x8b,0xc4,0x48,0x89,0x50,0x10,0x55,0x56,0x57}},
        {0x17d9e20, {0x48,0x81,0xc1,0x10,0x02,0x00,0x00}},
        {0x17d9e00, {0x48,0x81,0xc1,0x30,0x02,0x00,0x00}},
        {0x17d9e10, {0x48,0x81,0xc1,0x58,0x47,0x00,0x00}},
        {0x17d9e30, {0x48,0x81,0xc1,0x50,0x02,0x00,0x00}},
        {0xe6e7a0, {0x48,0x89,0x5c,0x24,0x08,0x57,0x48,0x83,0xec,0x20}},
        {0xb4e040, {0x48,0x89,0x4c,0x24,0x08,0x57,0x48,0x81,0xec,0x30}},
        {0xb27dd0, {0x48,0x89,0x54,0x24,0x10,0x53,0x56,0x57,0x48,0x83}},
        {0x257730, {0x40,0x53,0x48,0x83,0xec,0x20,0x48,0x8b,0xd9,0xe8}},
        {0x123d830, {0x4c,0x8b,0x49,0x60,0xc1,0xea,0x10,0x49,0x8b,0x41,0x08}},
    };
    for (const auto& entry : signatures)
        memcpy(memory + entry.first, entry.second.data(), entry.second.size());
    FH2ModApi api = {};
    api.hook_function = Function;
    api.hook_instruction = Instruction;
    api.enable_hooks = Enable;
    api.disable_hooks = Disable;
    api.log = Log;
#ifdef TRACKLOADER_PLAYER_PROBE
    TrackRaceProbe::api = &api;
    TrackRaceProbe::mod = reinterpret_cast<FH2Mod*>(1);
    TrackRaceProbe::base = image;
#endif
    TrackSave::Gate gate;
    TrackBinding::Runtime runtime(gate);
    std::string error;
    assert(runtime.Install(&api, reinterpret_cast<FH2Mod*>(1), image, error));

    memory[0x46e3f0] ^= 1;
    runtime.InstallPowerLapOptions();
    assert(!prepareHook && messages.back().find("signature did not match") != std::string::npos);
    memory[0x46e3f0] ^= 1;
    rejectHook = true;
    runtime.InstallPowerLapOptions();
    assert(!prepareHook && messages.back().find("registration failed") != std::string::npos);
    rejectHook = false;
    runtime.InstallPowerLapOptions();
    assert(prepareHook);
    memory[0xb4e040] ^= 1;
    runtime.InstallPowerLapTitle();
    assert(!titleHook && messages.back().find("title signature did not match") != std::string::npos);
    memory[0xb4e040] ^= 1;
    rejectHook = true;
    runtime.InstallPowerLapTitle();
    assert(!titleHook && messages.back().find("title hook registration failed") != std::string::npos);
    rejectHook = false;
    runtime.InstallPowerLapTitle();
    assert(titleHook);
    memory[0x123d830] ^= 1;
    runtime.InstallPowerLapName();
    assert(!nameHook && messages.back().find("table lookup signature did not match") != std::string::npos);
    memory[0x123d830] ^= 1;
    rejectHook = true;
    runtime.InstallPowerLapName();
    assert(!nameHook && messages.back().find("AI name lookup hook registration failed") != std::string::npos);
    rejectHook = false;
    runtime.InstallPowerLapName();
    assert(nameHook);
    Jump(0x123d830, reinterpret_cast<void*>(&FindNameTable));
    Jump(0xb4e040, reinterpret_cast<void*>(&LookupTitle));
    Jump(0xb27dd0, reinterpret_cast<void*>(&ConvertTitle));
    Jump(0x257730, reinterpret_cast<void*>(&ReleaseTitle));
    Setter(0x17d9e20, 0x228);
    Setter(0x17d9e00, 0x248);
    Setter(0x17d9e10, 0x4770);
    Setter(0x17d9e30, 0x268);
    assert(FlushInstructionCache(GetCurrentProcess(), memory, 0x365ad78));
    auto managerForName = reinterpret_cast<void*>(6);
    assert(!wcscmp(nameHook(managerForName, 7, 0xfffe), L"Stig"));
    assert(!wcscmp(nameHook(managerForName, 8, 0xfffe), L"original"));
    assert(!wcscmp(nameHook(managerForName, 7, 0x290b), L"original"));
    assert(!wcscmp(nameHook(nullptr, 7, 0xfffe), L"original"));
    assert(nameLookups == 2 && namePasses == 3);
    nameTable = 0xffff;
    assert(!wcscmp(nameHook(managerForName, 0xffff, 0xfffe), L"original"));
    assert(LastMessage("AI name string table unavailable") == "error: Power Lap: AI name string table unavailable");
    nameTable = 7;

    unsigned char manager[0x20] = {};
    const auto managerPointer = reinterpret_cast<uintptr_t>(manager);
    memcpy(memory + TrackLive::TrackManager, &managerPointer, sizeof managerPointer);
    int current = 10000;
    memcpy(manager + 8, &current, sizeof current);
    memcpy(manager + 12, &current, sizeof current);
    uintptr_t bucketTable[12] = {};
    bucketTable[11] = reinterpret_cast<uintptr_t>(&BucketMaximum);
    const auto table = reinterpret_cast<uintptr_t>(bucketTable);
    std::vector<unsigned char> options(0x4940);
    unsigned char component[0x220] = {};
    int raceId = 90750;
    memcpy(component + 0xb0, &raceId, sizeof raceId);
    const auto Run = [&]() { prepareHook(component, reinterpret_cast<void*>(2), options.data()); };
    const auto ShowTitle = [&]() {
        titleHook(reinterpret_cast<void*>(3), reinterpret_cast<void*>(5));
    };
    ShowTitle();
    assert(assignedTitle == reinterpret_cast<void*>(5) && titleLookups == 0);
    auto Reset = [&](unsigned char buckets, unsigned char cached,
                     int trackId = 10075, int routeId = 5075) {
        std::fill(options.begin(), options.end(), 0);
        memcpy(options.data() + 0x128, &trackId, sizeof trackId);
        memcpy(options.data() + 0x148, &routeId, sizeof routeId);
        options[0x228] = 12;
        options[0x248] = 11;
        options[0x4770] = cached;
        options[0x268] = buckets;
        for (unsigned i = 0; i < 8; ++i) {
            memcpy(options.data() + 0x360 + i * 0x700, &table, sizeof table);
            options[0x378 + i * 0x700] = 12;
        }
    };
    expectCounts = true;
    for (unsigned char cached : {0, 1, 11}) {
        Reset(1, cached);
        const auto calls = preparations;
        Run();
        assert(preparations == calls + 1);
        assert(options[0x228] == 2 && options[0x248] == 1 && options[0x268] == 1);
        assert(options[0x4770] == (cached > 1 ? 1 : cached) && options[0x378] == 2);
        assert(LastMessage("after AI preparation").find("Power Lap: after AI preparation track=10075 route=5075 total=2 Drivatars=1") == 0);
        assert(LastMessage("career AI participants created=") == "Power Lap: career AI participants created=1");
        assert(!wcscmp(nameHook(managerForName, nameTable, 0xfffe), L"Stig"));
        assert(!wcscmp(nameHook(managerForName, nameTable, 0x290b), L"original"));
    }
    nameTable = 8;
    assert(!wcscmp(nameHook(managerForName, 8, 0xfffe), L"Stig"));
    assert(!wcscmp(nameHook(managerForName, 7, 0xfffe), L"original"));
    nameTable = 7;
    Reset(8, 11);
    Run();
    for (unsigned i = 0; i < 8; ++i) assert(options[0x378 + i * 0x700] == 2);
    Reset(1, 11);
    changeNativeCount = true;
    Run();
    assert(LastMessage("after AI preparation").find("error: Power Lap: after AI preparation") == 0);
    changeNativeCount = false;
    ShowTitle();
    assert(assignedTitle == uiTitle && titleLookups == 1 && titleConversions == 1);
    assert(*reinterpret_cast<LONG*>(uiTitle + 0x10) == 1 && titleReleases == 0);
    missingTitle = true;
    ShowTitle();
    assert(assignedTitle == reinterpret_cast<void*>(5) && titleConversions == 1);
    assert(messages.back().find("registered intro title unavailable") != std::string::npos);
    missingTitle = false;
    failedConversion = true;
    ShowTitle();
    assert(assignedTitle == reinterpret_cast<void*>(5));
    assert(messages.back().find("intro title conversion failed") != std::string::npos);
    failedConversion = false;
    raceId = TrackBinding::SoloPowerLapRaceId;
    memcpy(component + 0xb0, &raceId, sizeof raceId);
    expectedOpponents = 0;
    for (unsigned char cached : {0, 1, 11}) {
        Reset(1, cached, TrackBinding::SoloPowerLapTrackId, TrackBinding::SoloPowerLapRouteId);
        Run();
        assert(options[0x228] == 1 && options[0x248] == 0 && options[0x268] == 1);
        assert(options[0x4770] == 0 && options[0x378] == 1);
        assert(LastMessage("after AI preparation").find(
            "Power Lap: after AI preparation track=10076 route=5076 total=1 Drivatars=0") == 0);
        assert(LastMessage("career AI participants created=") == "Power Lap: career AI participants created=0");
    }
    Reset(8, 11, TrackBinding::SoloPowerLapTrackId, TrackBinding::SoloPowerLapRouteId);
    Run();
    for (unsigned i = 0; i < 8; ++i) assert(options[0x378 + i * 0x700] == 1);
    Reset(1, 11, TrackBinding::SoloPowerLapTrackId, TrackBinding::SoloPowerLapRouteId);
    changeNativeCount = true;
    Run();
    assert(LastMessage("after AI preparation").find("error: Power Lap: after AI preparation") == 0);
    changeNativeCount = false;
    ShowTitle();
    assert(assignedTitle == reinterpret_cast<void*>(5));
    expectedOpponents = 1;
    raceId = 90750;
    memcpy(component + 0xb0, &raceId, sizeof raceId);
    expectCounts = false;
    // Other routes/worlds and in-progress world swaps must pass through unchanged.
    for (int selectedRace : {90750, TrackBinding::SoloPowerLapRaceId}) {
        memcpy(component + 0xb0, &selectedRace, sizeof selectedRace);
        const int selectedTrack = selectedRace == TrackBinding::SoloPowerLapRaceId ?
            TrackBinding::SoloPowerLapTrackId : 10075;
        const int selectedRoute = selectedRace == TrackBinding::SoloPowerLapRaceId ?
            TrackBinding::SoloPowerLapRouteId : 5075;
        for (unsigned mode = 0; mode < 5; ++mode) {
            Reset(1, 11, selectedTrack, selectedRoute);
            if (mode == 0) options[0x128] ^= 1;
            if (mode == 1) options[0x148] ^= 1;
            if (mode == 2) manager[8] ^= 1;
            if (mode == 3) manager[0x14] = 1;
            if (mode == 4) { int otherRace = 90752; memcpy(component + 0xb0, &otherRace, sizeof otherRace); }
            const auto before = options;
            const auto calls = preparations;
            Run();
            assert(options == before && preparations == calls + 1);
            const auto lookups = titleLookups;
            ShowTitle();
            assert(assignedTitle == reinterpret_cast<void*>(5) && titleLookups == lookups);
            if (mode == 2) manager[8] ^= 1;
            manager[0x14] = 0;
            if (mode == 4) memcpy(component + 0xb0, &selectedRace, sizeof selectedRace);
        }
    }
    memcpy(component + 0xb0, &raceId, sizeof raceId);
    for (int selectedRace : {90750, TrackBinding::SoloPowerLapRaceId}) {
        memcpy(component + 0xb0, &selectedRace, sizeof selectedRace);
        const int selectedTrack = selectedRace == TrackBinding::SoloPowerLapRaceId ?
            TrackBinding::SoloPowerLapTrackId : 10075;
        const int selectedRoute = selectedRace == TrackBinding::SoloPowerLapRaceId ?
            TrackBinding::SoloPowerLapRouteId : 5075;
        for (unsigned char buckets : {0, 9}) {
            Reset(buckets, 11, selectedTrack, selectedRoute);
            const auto before = options;
            Run();
            assert(options == before);
        }
    }
    memcpy(component + 0xb0, &raceId, sizeof raceId);
    Reset(1, 11);
    memset(options.data() + 0x360, 0, sizeof(uintptr_t));
    const auto before = options;
    assert(!runtime.ApplyPowerLapCounts(options.data()) && options == before);
    assert(VirtualFree(memory, 0, MEM_RELEASE));
    puts("Power Lap: grid, scoped title, isolated AI name, signature and registration failures passed");
}
