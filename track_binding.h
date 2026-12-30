#pragma once
#include "track_target.h"
#include "track_pose.h"
#include "track_save.h"
#include "track_ownership.h"
#include "track_live.h"
#include "track_jobs.h"
#include "track_lifecycle.h"
#include "track_bucket_list.h"
#include <windows.h>
#include <vector>
#ifdef TRACKLOADER_PLAYER_PROBE
#include "track_race_probe.h"
#endif

namespace TrackBinding {
constexpr uintptr_t MachineLaunch = 0x5641b0;
constexpr uintptr_t MachineUpdate = 0x55d070;
constexpr uintptr_t MachineDestroy = 0x5415c0;
constexpr uintptr_t SwapBegin = 0x93cfd0;
constexpr uintptr_t MachineVtable = 0x2c98cf0;
constexpr uintptr_t GroupParse = 0x50a2e0;
constexpr int SoloPowerLapRaceId = 90751;
constexpr int SoloPowerLapTrackId = 10076;
constexpr int SoloPowerLapRouteId = 5076;

struct Visit {
    TrackLifecycle::Names lifecycle;
    TrackTarget::Request target;
    TrackPose::Pose pose;
    uintptr_t profile = 0;
    void* component = nullptr;
    void* mainlandStartup = nullptr;
    unsigned swaps = 0;
    unsigned restores = 0;
    bool failed = false;
    bool destroyed = false;
    bool launched = false;
    bool startupLaunched = false;
    bool usedRequestFallback = false;
    TrackOwnership::Binding transitionOwner;
    TrackOwnership::Binding startupOwner;
    std::string error;
};
inline Visit*& Executing() {
    static thread_local Visit* visit = nullptr;
    return visit;
}
inline void*& ExecutingComponent() {
    static thread_local void* component = nullptr;
    return component;
}
class Execution {
    Visit* previous;
    void* previousComponent;
public:
    explicit Execution(Visit* visit, void* component = nullptr)
        : previous(Executing()), previousComponent(ExecutingComponent()) {
        Executing() = visit;
        ExecutingComponent() = component;
    }
    ~Execution() {
        Executing() = previous;
        ExecutingComponent() = previousComponent;
    }
    Execution(const Execution&) = delete;
    Execution& operator=(const Execution&) = delete;
};
inline bool Read(uintptr_t address, void* data, size_t size) {
    return TrackOwnership::Read(address, data, size);
}
inline bool Flow(void* component, uintptr_t base, const char* expected) {
    return TrackOwnership::Flow(component, base, expected);
}

class Runtime;
inline Runtime*& Instance() {
    static Runtime* instance = nullptr;
    return instance;
}

class Runtime {
    const FH2ModApi* api = nullptr;
    FH2Mod* mod = nullptr;
    uintptr_t base = 0;
    TrackSave::Gate& saves;
    TrackJobs::Ledger jobs;
    TrackJobs::ProfileBoundary profiles;
    Visit* dispatching = nullptr;
    Visit* bound = nullptr;
    std::thread::id gameThread;
    std::vector<FH2Hook*> hooks;
    bool installed = false;
    bool enabled = false;
    bool attempted = false;
    std::atomic<bool> powerLapTitle{false};
    std::atomic<bool> powerLapNameMissingTable{false};
    bool (*prepareGroup)(void*, void*, std::string&) = nullptr;
    void* preparationUser = nullptr;

    void Fail(Visit& visit, const std::string& error) {
        visit.failed = true;
        visit.error = error;
        if (api && api->log) api->log(mod, ("error: " + error + "; visit save gate retained").c_str());
    }
    static bool LaunchHook(void* component, const char* flow) { return Instance()->Launch(component, flow); }
    static void* ParseHook(void* parser, void* output, const char* filename) {
        return Instance()->Parse(parser, output, filename);
    }
    static void JobBeginHook(FH2Context* context, void*) {
        auto runtime = Instance();
        std::string error;
        FH2Context missing = {};
        if (!runtime->jobs.Begin(context ? *context : missing, runtime->base, error))
            runtime->api->log(runtime->mod, error.c_str());
    }
    static void* JobSubmitHook(void* service, void* output, void* filename, void* data,
                               void* resource, void* callback, bool asynchronous) {
        auto runtime = Instance();
        TrackJobs::Call call(runtime->jobs);
        return runtime->originalJobSubmit(service, output, filename, data, resource, callback, asynchronous);
    }
    static void JobCompleteHook(void* operation) {
        auto runtime = Instance();
        runtime->originalJobComplete(operation);
        runtime->jobs.Complete(operation);
    }
    static void* ProfileConstructorHook(void* profile) {
        auto runtime = Instance();
        void* result = runtime->originalProfileConstructor(profile);
        runtime->profiles.Constructed(reinterpret_cast<uintptr_t>(profile),
                                      reinterpret_cast<uintptr_t>(result), runtime->base);
        return result;
    }
    static void UpdateHook(void* component, float elapsed) { Instance()->Update(component, elapsed); }
    static void SwapHook(void* behavior) { Instance()->Swap(behavior); }
    static void RestoreHook(void* behavior) { Instance()->Restore(behavior); }
    static void DestroyHook(void* component) { Instance()->Destroy(component); }
    static void TargetHook(FH2Context* context, void*) {
        if (Executing() && !Executing()->failed && ExecutingComponent() == Executing()->component)
            TrackTarget::Override(context, nullptr);
    }
    static bool RestoringOwner() {
        auto visit = Executing();
        return visit && !visit->failed && ExecutingComponent() ==
            (visit->target.targetTrack == 542 ? visit->mainlandStartup : visit->component);
    }
    static void FacingHook(FH2Context* context, void*) {
        if (RestoringOwner()) TrackPose::Facing(context, nullptr);
    }
    static void PositionHook(FH2Context* context, void*) {
        if (RestoringOwner()) TrackPose::Position(context, nullptr);
    }
public:
    bool (*originalLaunch)(void*, const char*) = nullptr;
    void* (*originalParse)(void*, void*, const char*) = nullptr;
    void (*originalJobComplete)(void*) = nullptr;
    void* (*originalJobSubmit)(void*, void*, void*, void*, void*, void*, bool) = nullptr;
    void* (*originalProfileConstructor)(void*) = nullptr;
    void (*originalUpdate)(void*, float) = nullptr;
    void (*originalSwap)(void*) = nullptr;
    void (*originalRestore)(void*) = nullptr;
    void (*originalDestroy)(void*) = nullptr;

    explicit Runtime(TrackSave::Gate& gate) : saves(gate) {}
    bool SetGroupPreparation(bool (*prepare)(void*, void*, std::string&), void* user, std::string& error) {
        if (enabled || prepareGroup || !prepare || !user) {
            error = "native group preparation unavailable or already configured";
            return false;
        }
        prepareGroup = prepare;
        preparationUser = user;
        return true;
    }
    bool Install(const FH2ModApi* platform, FH2Mod* owner, uintptr_t gameBase, std::string& error) {
        if (attempted || Instance() || !platform || !owner || !gameBase ||
            !platform->hook_function || !platform->hook_instruction ||
            !platform->enable_hooks || !platform->disable_hooks || !platform->log) {
            error = "native visit binding services unavailable or already installed";
            return false;
        }
        attempted = true;
        struct Check { uintptr_t rva; const unsigned char* bytes; size_t size; };
        const unsigned char launch[] = {0x48, 0x8b, 0xc4, 0x55, 0x48, 0x8d, 0x68, 0xa1};
        const unsigned char update[] = {0x40, 0x53, 0x48, 0x83, 0xec, 0x30};
        const unsigned char swap[] = {0x40, 0x57, 0x48, 0x83, 0xec, 0x70};
        const unsigned char restore[] = {0x48, 0x8b, 0xc4, 0x55, 0x48, 0x8d, 0x68, 0xb8};
        const unsigned char destroy[] = {0x48, 0x89, 0x5c, 0x24, 0x08, 0x57, 0x48, 0x83, 0xec, 0x20};
        const unsigned char parse[] = {0x48,0x8b,0xc4,0x48,0x89,0x50,0x10};
        const Check checks[] = {
            {MachineLaunch, launch, sizeof launch}, {MachineUpdate, update, sizeof update},
            {SwapBegin, swap, sizeof swap}, {TrackPose::RestoreBegin, restore, sizeof restore},
            {MachineDestroy, destroy, sizeof destroy},
            {GroupParse, parse, sizeof parse},
            {TrackJobs::BeginSite, TrackJobs::BeginBytes, sizeof TrackJobs::BeginBytes},
            {TrackJobs::Completion, TrackJobs::CompletionBytes, sizeof TrackJobs::CompletionBytes},
            {TrackJobs::Submit, TrackJobs::SubmitBytes, sizeof TrackJobs::SubmitBytes},
            {TrackJobs::ProfileConstructor, TrackJobs::ProfileConstructorBytes, sizeof TrackJobs::ProfileConstructorBytes},
            {TrackTarget::PreparationSite, TrackTarget::PreparationBytes, sizeof TrackTarget::PreparationBytes},
            {TrackPose::FacingSite, TrackPose::FacingBytes, sizeof TrackPose::FacingBytes},
            {TrackPose::PositionSite, TrackPose::PositionBytes, sizeof TrackPose::PositionBytes},
            {TrackSave::MicroSaveBranch, TrackSave::MicroSaveBytes, sizeof TrackSave::MicroSaveBytes},
            {TrackSave::ProfileSaveBranch, TrackSave::ProfileSaveBytes, sizeof TrackSave::ProfileSaveBytes},
            {TrackSave::ProfileCleanupBranch, TrackSave::ProfileCleanupBytes, sizeof TrackSave::ProfileCleanupBytes},
            {TrackSave::DirectMicroSaveBranch, TrackSave::DirectMicroSaveBytes, sizeof TrackSave::DirectMicroSaveBytes},
        };
        for (const auto& check : checks) {
            unsigned char actual[16] = {};
            if (!Read(gameBase + check.rva, actual, check.size) || memcmp(actual, check.bytes, check.size)) {
                error = "unsupported native visit binding signature at RVA " + std::to_string(check.rva);
                return false;
            }
        }
        api = platform; mod = owner; base = gameBase;
        Instance() = this;
        const auto profileHook = api->hook_function(mod, "TrackLoaderCPS initial profile observation boundary",
            reinterpret_cast<void*>(base + TrackJobs::ProfileConstructor),
            reinterpret_cast<void*>(&ProfileConstructorHook),
            reinterpret_cast<void**>(&originalProfileConstructor));
        if (!profileHook || !originalProfileConstructor || !api->enable_hooks(mod, profileHook)) {
            error = "native profile observation hook could not be enabled";
            return false;
        }
        hooks = {profileHook,
            api->hook_function(mod, "TrackLoaderCPS persistence submission lifetime",
                               reinterpret_cast<void*>(base + TrackJobs::Submit),
                               reinterpret_cast<void*>(&JobSubmitHook), reinterpret_cast<void**>(&originalJobSubmit)),
            api->hook_instruction(mod, "TrackLoaderCPS persistence operation capture",
                                  reinterpret_cast<void*>(base + TrackJobs::BeginSite), JobBeginHook, nullptr),
            api->hook_function(mod, "TrackLoaderCPS persistence operation completion",
                               reinterpret_cast<void*>(base + TrackJobs::Completion),
                               reinterpret_cast<void*>(&JobCompleteHook), reinterpret_cast<void**>(&originalJobComplete)),
            api->hook_function(mod, "TrackLoaderCPS parsed group ownership",
                               reinterpret_cast<void*>(base + GroupParse),
                               reinterpret_cast<void*>(&ParseHook), reinterpret_cast<void**>(&originalParse)),
            api->hook_function(mod, "TrackLoaderCPS machine launch", reinterpret_cast<void*>(base + MachineLaunch),
                               reinterpret_cast<void*>(&LaunchHook), reinterpret_cast<void**>(&originalLaunch)),
            api->hook_function(mod, "TrackLoaderCPS machine update", reinterpret_cast<void*>(base + MachineUpdate),
                               reinterpret_cast<void*>(&UpdateHook), reinterpret_cast<void**>(&originalUpdate)),
            api->hook_function(mod, "TrackLoaderCPS scoped SwapTrack", reinterpret_cast<void*>(base + SwapBegin),
                               reinterpret_cast<void*>(&SwapHook), reinterpret_cast<void**>(&originalSwap)),
            api->hook_function(mod, "TrackLoaderCPS scoped RestoreCarPosition",
                               reinterpret_cast<void*>(base + TrackPose::RestoreBegin),
                               reinterpret_cast<void*>(&RestoreHook), reinterpret_cast<void**>(&originalRestore)),
            api->hook_function(mod, "TrackLoaderCPS machine destruction",
                               reinterpret_cast<void*>(base + MachineDestroy),
                               reinterpret_cast<void*>(&DestroyHook), reinterpret_cast<void**>(&originalDestroy)),
            api->hook_instruction(mod, "TrackLoaderCPS target arguments",
                                  reinterpret_cast<void*>(base + TrackTarget::PreparationSite), TargetHook, nullptr),
            api->hook_instruction(mod, "TrackLoaderCPS restore facing",
                                  reinterpret_cast<void*>(base + TrackPose::FacingSite), FacingHook, nullptr),
            api->hook_instruction(mod, "TrackLoaderCPS restore position",
                                  reinterpret_cast<void*>(base + TrackPose::PositionSite), PositionHook, nullptr),
            api->hook_instruction(mod, "TrackLoaderCPS visit microsave gate",
                                  reinterpret_cast<void*>(base + TrackSave::MicroSaveBranch), TrackSave::Override, &saves),
            api->hook_instruction(mod, "TrackLoaderCPS visit profile save gate",
                                  reinterpret_cast<void*>(base + TrackSave::ProfileSaveBranch), TrackSave::OverrideProfile, &saves),
            api->hook_instruction(mod, "TrackLoaderCPS visit profile cleanup gate",
                                  reinterpret_cast<void*>(base + TrackSave::ProfileCleanupBranch), TrackSave::OverrideProfile, &saves),
            api->hook_instruction(mod, "TrackLoaderCPS visit direct microsave gate",
                                  reinterpret_cast<void*>(base + TrackSave::DirectMicroSaveBranch), TrackSave::OverrideProfile, &saves),
        };
        for (auto hook : hooks) if (!hook) {
            api->disable_hooks(mod, profileHook);
            error = "native visit hook registration failed";
            api->log(mod, error.c_str());
            return false;
        }
        if (!originalProfileConstructor || !originalJobSubmit || !originalJobComplete || !originalParse || !originalLaunch || !originalUpdate ||
            !originalSwap || !originalRestore || !originalDestroy) {
            api->disable_hooks(mod, profileHook);
            error = "native visit hook original callbacks unavailable";
            api->log(mod, error.c_str());
            return false;
        }
        installed = true;
        return true;
    }
    bool Enable(std::string& error, bool sessionOnly = false) {
        if (!installed || enabled || saves.Held()) {
            error = "native visit hooks cannot be enabled in the current lifecycle";
            return false;
        }
        if (sessionOnly && !saves.ProtectSession(error)) return false;
        if (!api->enable_hooks(mod, nullptr)) {
            bool rolledBack = api->disable_hooks(mod, nullptr) != 0;
            if (!rolledBack) installed = false;
            error = rolledBack ? "native visit hooks failed to enable; disabled again" :
                                 "native visit hook enable/rollback failed; restart required";
            api->log(mod, error.c_str());
            return false;
        }
        enabled = true;
        return true;
    }
    bool Dispatch(Visit& visit, void (*load)(void*), void* user, std::string& error) {
        if (!enabled || !load || dispatching || bound || !saves.Held() ||
            !TrackTarget::Valid(visit.target) || !TrackPose::Valid(visit.pose) ||
            !TrackLifecycle::Valid(visit.lifecycle.group) ||
            visit.component || visit.mainlandStartup || visit.failed || visit.swaps || visit.restores ||
            visit.launched || visit.startupLaunched || visit.transitionOwner.Component() || visit.startupOwner.Component() ||
            ((visit.target.sourceTrack == 542) == (visit.target.targetTrack == 542))) {
            error = "native visit dispatch requires enabled hooks, held save gate and a fresh valid visit";
            return false;
        }
        gameThread = std::this_thread::get_id();
        if (!jobs.Idle(error)) return false;
        if (saves.SessionOnly() &&
            (visit.profile != saves.ProfileAddress() || !SessionProfileReady(visit.profile, error))) {
            if (visit.profile != saves.ProfileAddress())
                error = "native session visit profile does not match the held save owner";
            return false;
        }
        dispatching = &visit;
        struct Reset {
            Visit*& pending;
            ~Reset() { pending = nullptr; }
        } reset{dispatching};
        load(user);
        if (!visit.component && !visit.failed)
            Fail(visit, "custom dispatch did not produce a verified owned state machine");
        if (visit.failed) { error = visit.error; return false; }
        return true;
    }
    bool OnDunsfold() const {
        TrackLive::MapState map;
        std::string error;
        return TrackLive::CaptureMap(base, map, error) && map.Settled() && map.current == 10000;
    }

    void (*originalPowerLapOptions)(void*, void*, void*) = nullptr;
    void (*originalPowerLapTitle)(void*, void*) = nullptr;
    const wchar_t* (*originalPowerLapName)(void*, unsigned short, unsigned) = nullptr;
    static const wchar_t* PowerLapNameHook(void* manager, unsigned short table, unsigned key) {
        auto runtime = Instance();
#ifdef TRACKLOADER_PLAYER_PROBE
        unsigned short expected = 0xffff;
        if (manager && (key == 0xfffe || TrackRaceProbe::active.load())) {
            using TableIndex = unsigned short (*)(void*, unsigned);
            expected = reinterpret_cast<TableIndex>(runtime->base + 0x123d830)(manager, 0x801dfffe);
        }
#endif
        if (manager && key == 0xfffe) {
            using TableIndex = unsigned short (*)(void*, unsigned);
#ifdef TRACKLOADER_PLAYER_PROBE
            const auto index = expected;
#else
            const auto index = reinterpret_cast<TableIndex>(runtime->base + 0x123d830)(manager, 0x801dfffe);
#endif
            if (index != 0xffff && table == index) {
#ifdef TRACKLOADER_PLAYER_PROBE
                TrackRaceProbe::Name(table, index, key, true, L"Stig");
#endif
                return L"Stig";
            }
            if (index == 0xffff && !runtime->powerLapNameMissingTable.exchange(true))
                runtime->api->log(runtime->mod, "error: Power Lap: AI name string table unavailable");
        }
        const auto result = runtime->originalPowerLapName(manager, table, key);
#ifdef TRACKLOADER_PLAYER_PROBE
        TrackRaceProbe::Name(table, expected, key, false, result);
#endif
        return result;
    }
    void InstallPowerLapName() {
        // The text lookup may already be hooked by other platform mods; the
        // platform validates its original bytes and chains function hooks.
        const unsigned char tableIndex[] = {0x4c,0x8b,0x49,0x60,0xc1,0xea,0x10,0x49,0x8b,0x41,0x08};
        unsigned char actual[sizeof tableIndex] = {};
        if (!Read(base + 0x123d830, actual, sizeof actual) ||
            memcmp(actual, tableIndex, sizeof actual)) {
            api->log(mod, "error: Power Lap: AI name table lookup signature did not match");
            return;
        }
        void* original = nullptr;
        if (api->hook_function(mod, "Power Lap Stig localized name",
                reinterpret_cast<void*>(base + 0x123d780),
                reinterpret_cast<void*>(&PowerLapNameHook), &original) && original)
            originalPowerLapName = reinterpret_cast<const wchar_t*(*)(void*, unsigned short, unsigned)>(original);
        else
            api->log(mod, "error: Power Lap: AI name lookup hook registration failed");
    }
    static void PowerLapTitleHook(void* model, void* title) {
        auto runtime = Instance();
        const bool armed = runtime->powerLapTitle.load();
        const bool onDunsfold = armed && runtime->OnDunsfold();
        if (armed && !onDunsfold)
            runtime->api->log(runtime->mod, "Power Lap: intro title setter reached while Dunsfold was not settled");
        if (!armed || !onDunsfold) {
            runtime->originalPowerLapTitle(model, title);
            return;
        }
        void* localized = nullptr;
        reinterpret_cast<void*(*)(void**, unsigned)>(runtime->base + 0xb4e040)(&localized, 10075);
        if (!localized) {
            runtime->api->log(runtime->mod, "error: Power Lap: registered intro title unavailable");
            runtime->originalPowerLapTitle(model, title);
            return;
        }
        // The native conversion consumes the localized reference and returns a UI reference.
        void* replacement = nullptr;
        reinterpret_cast<void*(*)(void**, void**)>(runtime->base + 0xb27dd0)(&replacement, &localized);
        if (!replacement) {
            runtime->api->log(runtime->mod, "error: Power Lap: intro title conversion failed");
            runtime->originalPowerLapTitle(model, title);
            return;
        }
        runtime->originalPowerLapTitle(model, replacement);
        if (!InterlockedDecrement(reinterpret_cast<volatile LONG*>(
                static_cast<unsigned char*>(replacement) + 0x10)))
            reinterpret_cast<void(*)(void*)>(runtime->base + 0x257730)(replacement);
        runtime->api->log(runtime->mod, "Power Lap: intro title uses registered track 10075 name");
    }
    void InstallPowerLapTitle() {
        struct Check { uintptr_t rva; std::vector<unsigned char> bytes; };
        const Check checks[] = {
            {0xe6e7a0, {0x48,0x89,0x5c,0x24,0x08,0x57,0x48,0x83,0xec,0x20}},
            {0xb4e040, {0x48,0x89,0x4c,0x24,0x08,0x57,0x48,0x81,0xec,0x30}},
            {0xb27dd0, {0x48,0x89,0x54,0x24,0x10,0x53,0x56,0x57,0x48,0x83}},
            {0x257730, {0x40,0x53,0x48,0x83,0xec,0x20,0x48,0x8b,0xd9,0xe8}},
        };
        for (const auto& check : checks) {
            unsigned char actual[16] = {};
            if (!Read(base + check.rva, actual, check.bytes.size()) ||
                memcmp(actual, check.bytes.data(), check.bytes.size())) {
                api->log(mod, ("error: Power Lap: title signature did not match at RVA " +
                              std::to_string(check.rva)).c_str());
                return;
            }
        }
        void* original = nullptr;
        if (api->hook_function(mod, "Power Lap scoped intro title",
                reinterpret_cast<void*>(base + 0xe6e7a0),
                reinterpret_cast<void*>(&PowerLapTitleHook), &original) && original)
            originalPowerLapTitle = reinterpret_cast<void(*)(void*, void*)>(original);
        else
            api->log(mod, "error: Power Lap: intro title hook registration failed");
    }
    bool PowerLapOptions(void* options, int expectedTrack, int expectedRoute) const {
        int track = 0, route = 0;
        const auto address = reinterpret_cast<uintptr_t>(options);
        return options && Read(address + 0x128, &track, sizeof track) &&
            Read(address + 0x148, &route, sizeof route) &&
            track == expectedTrack && route == expectedRoute && OnDunsfold();
    }
    bool ApplyPowerLapCounts(void* options, unsigned char opponents = 1) {
        using SetCount = void(*)(void*, unsigned char);
        const auto address = reinterpret_cast<uintptr_t>(options);
        unsigned char buckets = 0, cached = 0;
        SetCount setMaximum[8] = {};
        if (!Read(address + 0x268, &buckets, sizeof buckets) || !buckets || buckets > 8 ||
            !Read(address + 0x4770, &cached, sizeof cached)) {
            api->log(mod, "error: Power Lap: unsupported native grid layout; count override not applied");
            return false;
        }
        for (unsigned i = 0; i < buckets; ++i) {
            uintptr_t table = 0, setter = 0;
            if (!TrackOwnership::Pointer(address + 0x360 + i * 0x700, table) ||
                !TrackOwnership::Pointer(table + 0x58, setter)) {
                api->log(mod, "error: Power Lap: bucket limit setter unavailable; count override not applied");
                return false;
            }
            setMaximum[i] = reinterpret_cast<SetCount>(setter);
        }
        // Career presets carry independent total-grid and per-bucket limits.
        const unsigned char total = static_cast<unsigned char>(opponents + 1);
        reinterpret_cast<SetCount>(base + 0x17d9e20)(options, total);
        reinterpret_cast<SetCount>(base + 0x17d9e00)(options, opponents);
        reinterpret_cast<SetCount>(base + 0x17d9e10)(options, cached > opponents ? opponents : cached);
        reinterpret_cast<SetCount>(base + 0x17d9e30)(options, 1);
        for (unsigned i = 0; i < buckets; ++i)
            setMaximum[i](reinterpret_cast<void*>(address + 0x360 + i * 0x700), total);
        return true;
    }
    void LogPowerLapCounts(void* options, const char* phase, unsigned char expectedOpponents,
                           int trackId, int routeId) const {
        unsigned char total = 0, opponents = 0, cached = 0, buckets = 0;
        const auto address = reinterpret_cast<uintptr_t>(options);
        if (!Read(address + 0x228, &total, sizeof total) ||
            !Read(address + 0x248, &opponents, sizeof opponents) ||
            !Read(address + 0x4770, &cached, sizeof cached) ||
            !Read(address + 0x268, &buckets, sizeof buckets)) {
            api->log(mod, "error: Power Lap: grid count readback failed");
            return;
        }
        const std::string message = std::string(total == expectedOpponents + 1 &&
            opponents == expectedOpponents && cached <= expectedOpponents &&
            buckets == 1 ? "Power Lap: " : "error: Power Lap: ") + phase +
            " track=" + std::to_string(trackId) + " route=" + std::to_string(routeId) +
            " total=" + std::to_string(total) +
            " Drivatars=" + std::to_string(opponents) + " cached=" + std::to_string(cached) +
            " buckets=" + std::to_string(buckets);
        api->log(mod, message.c_str());
    }
    static void PowerLapOptionsHook(void* component, void* event, void* options) {
        auto runtime = Instance();
        int raceId = 0;
        const bool powerLap = component &&
            Read(reinterpret_cast<uintptr_t>(component) + 0xb0, &raceId, sizeof raceId) &&
            raceId == 90750 && runtime->PowerLapOptions(options, 10075, 5075);
        const bool soloPowerLap = raceId == SoloPowerLapRaceId &&
            runtime->PowerLapOptions(options, SoloPowerLapTrackId, SoloPowerLapRouteId);
        const bool supportedRace = powerLap || soloPowerLap;
        const unsigned char expectedOpponents = soloPowerLap ? 0 : 1;
        const int trackId = soloPowerLap ? SoloPowerLapTrackId : 10075;
        const int routeId = soloPowerLap ? SoloPowerLapRouteId : 5075;
        runtime->powerLapTitle.store(powerLap);
#ifdef TRACKLOADER_PLAYER_PROBE
        if (supportedRace) TrackRaceProbe::BeginSetup();
        TrackRaceProbe::Preparation preparation(supportedRace);
#endif
        if (runtime->OnDunsfold()) {
            int track = 0, route = 0;
            const auto address = reinterpret_cast<uintptr_t>(options);
            if (options && Read(address + 0x128, &track, sizeof track) &&
                Read(address + 0x148, &route, sizeof route)) {
                const std::string message = "Power Lap: career AI builder entered race=" +
                    std::to_string(raceId) + " track=" + std::to_string(track) +
                    " route=" + std::to_string(route) + (supportedRace ? " matched" : " not matched");
                runtime->api->log(runtime->mod, message.c_str());
            } else {
                runtime->api->log(runtime->mod, "error: Power Lap: career AI options identity unreadable");
            }
        }
        if (supportedRace && runtime->ApplyPowerLapCounts(options, expectedOpponents))
            runtime->LogPowerLapCounts(options, "before AI preparation", expectedOpponents,
                                       trackId, routeId);
        runtime->originalPowerLapOptions(component, event, options);
        if (supportedRace) {
            runtime->LogPowerLapCounts(options, "after AI preparation", expectedOpponents,
                                       trackId, routeId);
            uintptr_t begin = 0, end = 0;
            const auto owner = reinterpret_cast<uintptr_t>(component);
            if (Read(owner + 0x1e0, &begin, sizeof begin) &&
                Read(owner + 0x1e8, &end, sizeof end) && end >= begin && (end - begin) % 16 == 0) {
                const auto count = (end - begin) / 16;
                const std::string message = std::string(count == expectedOpponents ? "Power Lap: " : "error: Power Lap: ") +
                    "career AI participants created=" + std::to_string(count);
                runtime->api->log(runtime->mod, message.c_str());
#ifdef TRACKLOADER_PLAYER_PROBE
                TrackRaceProbe::Participants(begin, end);
#endif
            } else {
                runtime->api->log(runtime->mod, "error: Power Lap: career AI participant readback failed");
            }
        }
    }
    void InstallPowerLapOptions() {
        const unsigned char prepare[] = {0x48,0x8b,0xc4,0x48,0x89,0x50,0x10,0x55,0x56,0x57};
        const unsigned char total[] = {0x48,0x81,0xc1,0x10,0x02,0x00,0x00};
        const unsigned char opponents[] = {0x48,0x81,0xc1,0x30,0x02,0x00,0x00};
        const unsigned char cached[] = {0x48,0x81,0xc1,0x58,0x47,0x00,0x00};
        const unsigned char buckets[] = {0x48,0x81,0xc1,0x50,0x02,0x00,0x00};
        struct Check { uintptr_t rva; const unsigned char* bytes; size_t size; };
        const Check checks[] = {
            {0x46e3f0, prepare, sizeof prepare}, {0x17d9e20, total, sizeof total},
            {0x17d9e00, opponents, sizeof opponents}, {0x17d9e10, cached, sizeof cached},
            {0x17d9e30, buckets, sizeof buckets},
        };
        for (const auto& check : checks) {
            unsigned char actual[16] = {};
            if (!Read(base + check.rva, actual, check.size) ||
                memcmp(check.bytes, actual, check.size)) {
                api->log(mod, ("error: Power Lap: grid signature did not match at RVA " +
                              std::to_string(check.rva)).c_str());
                return;
            }
        }
        void* original = nullptr;
        if (api->hook_function(mod, "Power Lap career AI participant builder",
                               reinterpret_cast<void*>(base + 0x46e3f0),
                               reinterpret_cast<void*>(&PowerLapOptionsHook), &original) && original) {
            originalPowerLapOptions = reinterpret_cast<void(*)(void*, void*, void*)>(original);
        } else {
            api->log(mod, "error: Power Lap: career AI hook registration failed");
        }
    }

    void* Parse(void* parser, void* output, const char* filename) {
        Visit* visit = dispatching;
        bool startup = false;
        std::string expectedFile = visit ? visit->lifecycle.Entity(
            visit->target.targetTrack == 542 ? "return" : "enter") + ".xml" : "";
        if (!visit && bound && Executing() == bound && ExecutingComponent() == bound->component &&
            bound->target.targetTrack == 542) {
            visit = bound;
            startup = true;
            expectedFile = visit->lifecycle.Entity("mainland") + ".xml";
        }
        bool matching = visit && filename && expectedFile == filename;
        if (!visit && filename && !strcmp(filename, "entities_route_offline_freeroam.xml") &&
            OnDunsfold()) {
            powerLapTitle.store(false);
            api->log(mod, "Power Lap: restoring the Dunsfold free-roam group");
            void* result = originalParse(parser, output, "entities_trackloadercps_postrace.xml");
#ifdef TRACKLOADER_PLAYER_PROBE
            TrackRaceProbe::Parse("entities_trackloadercps_postrace.xml", output);
#endif
            return result;
        }
        void* result = originalParse(parser, output, filename);
#ifdef TRACKLOADER_PLAYER_PROBE
        TrackRaceProbe::Parse(filename, output);
#endif
        if (!matching) return result;
        if (visit->failed) return result;
        if (gameThread != std::this_thread::get_id()) {
            Fail(*visit, "native group parsing moved off the visit dispatch thread");
            return result;
        }
        std::string error;
        std::string expectedFlow = visit->lifecycle.Flow(startup ? "resume_mainland" :
            visit->target.targetTrack == 542 ? "return_mainland" : "enter");
        auto& ownership = startup ? visit->startupOwner : visit->transitionOwner;
        if (!ownership.Capture(output, base, expectedFlow.c_str(), error)) {
            Fail(*visit, "native group ownership failed: " + error);
            return result;
        }
        if (startup) visit->mainlandStartup = ownership.Component();
        else {
            visit->component = ownership.Component();
            bound = visit;
        }
        return result;
    }
    bool Launch(void* component, const char* flow) {
        Visit* visit = bound && (component == bound->component || component == bound->mainlandStartup) ? bound : nullptr;
        if (visit) {
            bool startup = component == visit->mainlandStartup;
            std::string expected = visit->lifecycle.Flow(startup ? "resume_mainland" :
                visit->target.targetTrack == 542 ? "return_mainland" : "enter");
            bool& launched = startup ? visit->startupLaunched : visit->launched;
            if (gameThread != std::this_thread::get_id() || !flow || expected != flow ||
                !Flow(component, base, expected.c_str()) || launched) {
                Fail(*visit, "owned native state machine launch has wrong thread/flow or is repeated");
            }
            if (visit->failed) return false;
            std::string error;
            void* machine = (startup ? visit->startupOwner : visit->transitionOwner).Component();
            if (!prepareGroup || !prepareGroup(preparationUser, machine, error)) {
                Fail(*visit, error.empty() ? "custom lifecycle registry preparation unavailable" : error);
                return false;
            }
            launched = true;
        }
        const char* launchFlow = flow;
        if (!visit && TrackBucketList::IsBucketListActivationFlow(flow)) {
            TrackLive::MapState map;
            std::string mapError;
            if (!TrackLive::CaptureMap(base, map, mapError)) {
                std::string message = "error: Top Gear: cannot identify map for Bucket List activation";
                if (!mapError.empty()) message += ": " + mapError;
                api->log(mod, message.c_str());
            } else if (!map.Settled() && (map.current == 10000 || map.target == 10000)) {
                api->log(mod, "error: Top Gear: canceled Bucket List activation during Dunsfold transition");
                return false;
            } else {
                launchFlow = TrackBucketList::RedirectDunsfoldActivation(
                    flow, map.Settled() && map.current == 10000);
            }
        }
        Execution scope(visit && !visit->failed ? visit : nullptr, component);
        bool result = originalLaunch(component, launchFlow);
        if (launchFlow != flow)
            api->log(mod, result ?
                "Top Gear: redirected Dunsfold Bucket List activation to solo Power Lap" :
                "error: Top Gear: Dunsfold Bucket List activation redirect was rejected");
#ifdef TRACKLOADER_PLAYER_PROBE
        TrackRaceProbe::Flow(launchFlow, result);
#endif
#ifdef TRACKLOADER_COMPARISON_DIAGNOSTICS
        static std::atomic<unsigned> flowSamples{0};
        TrackLive::MapState map;
        std::string mapError;
        if (launchFlow && TrackLive::CaptureMap(base, map, mapError) &&
            (map.current == 542 || map.current == 308 || map.current >= 10000) &&
            flowSamples.fetch_add(1, std::memory_order_relaxed) < 800) {
            api->log(mod, ("comparison flow: " + std::string(launchFlow) + " accepted=" +
                std::to_string(result) + " current=" + std::to_string(map.current) +
                " target=" + std::to_string(map.target)).c_str());
        }
#endif
        if (visit && !result) Fail(*visit, "native engine rejected the owned custom state machine launch");
        return result;
    }
    void Update(void* component, float elapsed) {
        Visit* visit = bound && (bound->component == component || bound->mainlandStartup == component) ? bound : nullptr;
        if (visit && gameThread != std::this_thread::get_id()) {
            Fail(*visit, "custom state machine moved off its dispatch thread");
            visit = nullptr;
        }
        if (visit && !(component == visit->mainlandStartup ? visit->startupLaunched : visit->launched)) {
            Fail(*visit, "owned native state machine updated before its launch");
            visit = nullptr;
        }
        std::string expected = visit ? visit->lifecycle.Flow(visit->mainlandStartup == component ? "resume_mainland" :
            visit->target.targetTrack == 542 ? "return_mainland" : "enter") : "";
        if (visit && !Flow(component, base, expected.c_str())) {
            Fail(*visit, "bound native state machine changed its target flow");
            visit = nullptr;
        }
        Execution scope(visit && !visit->failed ? visit : nullptr, component);
        originalUpdate(component, elapsed);
    }
    void Swap(void* behavior) {
        Visit* visit = Executing();
        if (!visit || visit->failed) {
            TrackLive::MapState before;
            std::string error;
            const bool observe = TrackLive::CaptureMap(base, before, error) &&
                (before.current >= 10000 || before.target >= 10000 ||
                 before.current == 308 || before.target == 308
#ifdef TRACKLOADER_COMPARISON_DIAGNOSTICS
                 || before.current == 542
#endif
                );
            originalSwap(behavior);
            if (observe) {
                api->log(mod, ("native unowned SwapTrack from " +
                    std::to_string(before.current) + " (previous target " +
                    std::to_string(before.target) + "): " + TrackLive::DescribeLoad(base)).c_str());
            }
            return;
        }
        if (ExecutingComponent() != visit->component) {
            Fail(*visit, "native SwapTrack appeared in mainland startup rather than its transition");
            originalSwap(behavior);
            return;
        }
        if (visit->swaps) {
            Fail(*visit, "duplicate native SwapTrack in the custom transition");
            originalSwap(behavior);
            return;
        }
        TrackTarget::Scope scope(visit->target);
        originalSwap(behavior);
        std::string error;
        if (scope.Missed() && visit->target.targetTrack == 542 && saves.Held()) {
            TrackLive::MapState map;
            unsigned char actual[sizeof TrackTarget::RequestBytes] = {};
            // SwapTrack broadcasts to registered listeners. If the request listener
            // was skipped, stage the verified return only while no swap is in flight.
            if (TrackLive::CaptureMap(base, map, error) && map.Settled() &&
                map.current == visit->target.sourceTrack &&
                Read(base + TrackTarget::RequestSite, actual, sizeof actual) &&
                !memcmp(actual, TrackTarget::RequestBytes, sizeof actual)) {
                alignas(16) float position[4];
                memcpy(position, visit->target.position, sizeof position);
                using StageRequest = void (*)(void*, int, const float*, float);
                reinterpret_cast<StageRequest>(base + TrackTarget::RequestSite)(
                    reinterpret_cast<void*>(map.manager), visit->target.targetTrack,
                    position, visit->target.heading);
                TrackLive::MapState staged;
                if (TrackLive::CaptureMap(base, staged, error) && staged.manager == map.manager &&
                    staged.target == visit->target.targetTrack) {
                    visit->usedRequestFallback = true;
                    ++visit->swaps;
                    api->log(mod, "native SwapTrack listener skipped; mainland Airport request staged");
                    return;
                }
                Fail(*visit, "could not verify the staged mainland Airport request");
                return;
            }
        }
        if (!scope.Complete(error) || ++visit->swaps != 1) Fail(*visit, "native visit target binding failed: " + error);
        else api->log(mod, ("native SwapTrack bound to track " + std::to_string(visit->target.targetTrack) +
                            " (unstaged descriptor track " + std::to_string(scope.ObservedTrack()) + ")").c_str());
    }
    void Restore(void* behavior) {
        Visit* visit = Executing();
        if (!visit || visit->failed) { originalRestore(behavior); return; }
        void* expected = visit->target.targetTrack == 542 ? visit->mainlandStartup : visit->component;
        if (!expected || ExecutingComponent() != expected) {
            Fail(*visit, "native car restoration appeared outside its bound arrival machine");
            originalRestore(behavior);
            return;
        }
        if (visit->restores) {
            Fail(*visit, "duplicate native car restoration in the custom transition");
            originalRestore(behavior);
            return;
        }
        TrackPose::Scope scope(visit->pose);
        originalRestore(behavior);
        std::string error;
        if (!scope.Complete(error) || ++visit->restores != 1) Fail(*visit, "native visit car restoration failed: " + error);
    }
    void Destroy(void* component) {
        if (bound && (bound->component == component || bound->mainlandStartup == component)) {
            bound->destroyed = true;
            Fail(*bound, "bound custom state machine was destroyed before verified completion");
        }
        Execution scope(nullptr);
        originalDestroy(component);
    }
    bool FinishEntry(Visit& visit, int currentTrack, bool settled, bool gameplayReady, std::string& error) {
        uintptr_t execution = 0;
        if (bound != &visit || visit.failed || visit.destroyed ||
            gameThread != std::this_thread::get_id() || !saves.Held() ||
            visit.target.targetTrack < 10000 || currentTrack != visit.target.targetTrack ||
            !settled || !gameplayReady || visit.swaps != 1 || visit.restores != 1 ||
            !visit.launched ||
            !Read(reinterpret_cast<uintptr_t>(visit.component) + 0xf0, &execution, sizeof execution) ||
            execution) {
            error = "custom entry has not completed with verified native gameplay; binding retained";
            return false;
        }
        bound = nullptr;
        visit.transitionOwner.Reset();
        return true;
    }
    bool ReturnComplete(Visit& visit, std::string& error) const {
        uintptr_t transition = 0, startup = 0;
        if (bound != &visit || visit.failed || visit.destroyed ||
            gameThread != std::this_thread::get_id() || visit.target.targetTrack != 542 ||
            visit.swaps != 1 || visit.restores != 1 || !visit.mainlandStartup ||
            !visit.launched || !visit.startupLaunched ||
            !Read(reinterpret_cast<uintptr_t>(visit.component) + 0xf0, &transition, sizeof transition) ||
            !Read(reinterpret_cast<uintptr_t>(visit.mainlandStartup) + 0xf0, &startup, sizeof startup) ||
            transition || startup) {
            error = "native mainland transition/startup is incomplete; binding and save gate retained";
            return false;
        }
        return true;
    }
    bool FinishReturn(Visit& visit, const TrackSave::ReturnState& state, std::string& error,
                      bool allowCareerChanges = false) {
        if (!ReturnComplete(visit, error) || !saves.Release(state, error, allowCareerChanges)) return false;
        bound = nullptr;
        visit.startupOwner.Reset();
        visit.transitionOwner.Reset();
        return true;
    }
    bool FinishSessionReturnObserved(Visit& visit, const TrackLive::CarState& departure,
                                     uintptr_t activePlayerCar, uintptr_t module,
                                     bool gameplayReady, std::string& error) {
        if (!saves.SessionOnly() || !ReturnComplete(visit, error)) {
            if (!saves.SessionOnly()) error = "session-only return requires permanent save protection";
            return false;
        }
        TrackLive::MapState map;
        TrackLive::CarState current;
        TrackLive::MicroSaveState microSave;
        if (!TrackLive::CaptureMap(base, map, error) ||
            !TrackLive::CaptureCar(base, activePlayerCar, current, error) ||
            !TrackLive::VerifyReturn(departure, current, map, error) ||
            !TrackLive::CaptureMicroSave(base, module, microSave, error) ||
            !jobs.Idle(error)) return false;
        if (!microSave.Idle() || !gameplayReady) {
            error = "native session mainland return is not idle/gameplay-ready";
            return false;
        }
        bound = nullptr;
        visit.startupOwner.Reset();
        visit.transitionOwner.Reset();
        return true;
    }
    bool FinishReturnObserved(Visit& visit, const TrackLive::CarState& departure,
                              uintptr_t activePlayerCar, TrackSave::ReturnState state,
                              std::string& error, bool allowCareerChanges = false) {
        if (gameThread != std::this_thread::get_id()) {
            error = "native return observation must run on the visit dispatch thread";
            return false;
        }
        TrackLive::MapState map;
        TrackLive::CarState current;
        TrackLive::MicroSaveState microSave;
        if (!TrackLive::CaptureMap(base, map, error) ||
            !TrackLive::CaptureCar(base, activePlayerCar, current, error) ||
            !TrackLive::VerifyReturn(departure, current, map, error) ||
            !TrackLive::CaptureMicroSave(base, state.module, microSave, error)) return false;
        if (!microSave.Idle()) {
            error = "native microsave job remains owned; return save gate retained";
            return false;
        }
        if (!jobs.Idle(error)) return false;
        state.currentTrack = map.current;
        state.targetTrack = map.target;
        state.pendingTrackJob = map.pendingJob;
        state.originalPoseRestored = true;
        state.pendingSaveJob = 0;
        return FinishReturn(visit, state, error, allowCareerChanges);
    }
    bool PersistenceIdle(std::string& error) const { return jobs.Idle(error); }
    bool SessionProtectionActive() const { return enabled && saves.SessionOnly(); }
    bool SessionProfileReady(uintptr_t profile, std::string& error) const {
        if (!enabled) {
            error = "native profile observation requires active persistence hooks";
            return false;
        }
        return (saves.TestBypass() || profiles.Contains(profile, error)) && jobs.Idle(error);
    }
    Runtime(const Runtime&) = delete;
    Runtime& operator=(const Runtime&) = delete;
};
}
