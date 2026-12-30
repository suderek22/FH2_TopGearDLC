#pragma once
#include "track_player.h"
#include "track_group.h"
#include "track_flow.h"
#include "track_diag.h"
#include "track_garage_trace.h"
#include "track_visit.h"
#include "track_time_weather.h"
#ifdef TRACKLOADER_TEST_TIME_TRIAL
#include "track_time_trial.h"
#endif
#include "track_pause_map.h"
#include "track_save_sanitize.h"
#include "track_mod_save.h"
#include "track_bucket_list.h"
#include <atomic>
#include <cstdint>
#include <mutex>

namespace TrackSession {
class Driver {
    enum class State { Unavailable, Ready, Entering, Driving, Returning, Failed };
    mutable std::mutex mutex;
    State state = State::Unavailable;
    const FH2ModApi* api = nullptr;
    FH2Mod* mod = nullptr;
    const TrackVisit::Api* cooperation = nullptr;
    uintptr_t base = 0;
    int track = 0;
    int request = 0;
    ULONGLONG deadline = 0;
    TrackPose::Pose arrival = {};
    TrackLifecycle::Names lifecycle;
    bool restoreSaving = false;
    // Native saving stays on (mainland and track); on the track only once the save sanitizer is armed.
    bool saveDuringVisit = false;
    bool deferredHooks = false;
    bool trackSaving = false;
    ULONGLONG saveWait = 0;
    TrackModSave::Store modSave;
    std::atomic<bool> bucketListProgressPending{false};
    ULONGLONG bucketListSaveRetryAt = 0;
#ifdef TRACKLOADER_TEST_TIME_TRIAL
    TrackTimeTrial::Run timeTrial;
    bool timeTrialPositionWarningLogged = false;
    ULONGLONG timeTrialPositionLogAt = 0;
    bool timeTrialCompletionPending = false;
    uint64_t timeTrialElapsedMs = 0;
    ULONGLONG timeTrialSaveRetryAt = 0;
#endif
    TrackTimeWeather::Preset timeWeather;
    TrackTimeWeather::Snapshot originalTimeWeather;
    bool timeWeatherCaptured = false;
    bool timeWeatherApplied = false;
    TrackPauseMap::Preset pauseMap;
    TrackPauseMap::Swap pauseSwap;
    bool pauseMapTried = false;
    TrackLive::CarState departure;
    TrackLive::CarState mainlandArrival;
    TrackSave::Gate saves;
    TrackBinding::Runtime bridge{saves};
    TrackPlayer::Owners owners;
    TrackPlayer::Car handOfGodCar;
    bool handOfGodWasEnabled = false;
    ULONGLONG nextHandOfGodCheck = 0;
    TrackGroup::Loader loader;
    TrackFlow::Registry flows;
    TrackBinding::Visit entry, returned;
    std::string detail = "experimental runtime not initialized";
    std::string submissionError;
    bool airportCorrectionAttempted = false;
    bool airportRestoreLogged = false;
    bool inHomespace = false;
    ULONGLONG nextLoadObservation = 0;
    std::string lastLoadObservation;
    static void ResetVisit(TrackBinding::Visit& visit) {
        visit.target = {};
        visit.pose = {};
        visit.profile = 0;
        visit.component = nullptr;
        visit.mainlandStartup = nullptr;
        visit.swaps = 0;
        visit.restores = 0;
        visit.failed = false;
        visit.destroyed = false;
        visit.launched = false;
        visit.startupLaunched = false;
        visit.usedRequestFallback = false;
        visit.transitionOwner.Reset();
        visit.startupOwner.Reset();
        visit.error.clear();
    }
    static void TickCallback(void* user, void* pause, int canEnter) {
        static_cast<Driver*>(user)->Tick(pause, canEnter != 0);
    }
    static void BucketListProgressHook(FH2Context* context, void* user) {
        if (context && user && TrackBucketList::IsTestChallengeCompleted(context->rdi))
            static_cast<Driver*>(user)->bucketListProgressPending.store(true, std::memory_order_release);
    }
    static void LoadCallback(void* user) {
        auto self = static_cast<Driver*>(user);
        self->loader.Submit(self->state == State::Returning, self->submissionError, self->lifecycle);
    }
    static bool PrepareGroupCallback(void* user, void* group, std::string& error) {
        auto self = static_cast<Driver*>(user);
        return self->flows.Ensure(group, error, self->lifecycle);
    }
    // An entry that failed before its state machine launched never left mainland free roam.
    // Holding the lease would keep blocking the native pause menu for the rest of the session.
    void ReleaseUnlaunchedEntry() {
        if (state != State::Entering || !cooperation || !cooperation->held() ||
            entry.launched || entry.swaps || entry.restores) return;
        TrackLive::MapState map;
        std::string error;
        if (!TrackLive::CaptureMap(base, map, error) || !map.Settled() || map.current != 542) return;
        char message[512] = {};
        if (cooperation->release(message, sizeof message))
            api->log(mod, "failed entry never launched; mainland pause menu released");
        else
            api->log(mod, ("error: failed entry could not release the mainland pause menu: " +
                           std::string(message)).c_str());
    }
    void Fail(const std::string& error) {
        saves.PassThrough(false);
        TrackSaveSanitize::Disarm();
        RestorePauseMap();
        ReleaseUnlaunchedEntry();
        state = State::Failed;
        detail = error;
        api->log(mod, ("error: " + error +
            (saves.Held() ? "; experimental saving remains disabled; restart required" :
                                   "; no custom visit started")).c_str());
    }
    void RefuseEntry(const std::string& error) {
        request = 0;
        saveWait = 0;
        owners.Reset();
        departure = {};
        timeWeatherCaptured = false;
        detail = "entry refused before swap: " + error;
        api->log(mod, ("error: " + detail).c_str());
    }
    // An in-flight native save must finish before a transition holds the save gate.
    bool SavesIdle(std::string& error) {
        TrackLive::MicroSaveState micro;
        if (!TrackLive::CaptureMicroSave(base, owners.Module(), micro, error)) return false;
        if (!micro.Idle()) {
            error = "native microsave job remains pending; job=" + std::to_string(micro.job) +
                " control=" + std::to_string(micro.control);
            return false;
        }
        return bridge.SessionProfileReady(owners.ProfileAddress(), error);
    }
    bool WaitForSaves(const char* phase) {
        if (!saveWait) {
            saveWait = GetTickCount64();
            api->log(mod, (std::string(phase) + " waits for the in-flight native save to finish").c_str());
        }
        return GetTickCount64() - saveWait < 20000;
    }
    void MarkVisited() {
        std::string error;
        if (!modSave.Ready()) return;
        const auto key = TrackModSave::FirstVisitKey(track);
        if (modSave.Get(key) == "1") return;
        if (modSave.Set(key, "1", error))
            api->log(mod, ("mod save " + modSave.Path() + ": " + key + "=1").c_str());
        else api->log(mod, ("error: mod save: " + error).c_str());
    }
    void SaveBucketListProgress() {
        if (!bucketListProgressPending.load(std::memory_order_acquire) || !modSave.Ready()) return;
        const char* key = "BucketListChallenge_77_Completed";
        if (modSave.Get(key) == "1") {
            bucketListProgressPending.store(false, std::memory_order_release);
            return;
        }
        const ULONGLONG now = GetTickCount64();
        if (now < bucketListSaveRetryAt) return;
        std::string error;
        if (!modSave.Set(key, "1", error)) {
            bucketListSaveRetryAt = now + 5000;
            api->log(mod, ("error: mod save Bucket List completion: " + error).c_str());
            return;
        }
        bucketListProgressPending.store(false, std::memory_order_release);
        bucketListSaveRetryAt = 0;
        api->log(mod, ("mod save " + modSave.Path() + ": " + key + "=1").c_str());
    }
#ifdef TRACKLOADER_TEST_TIME_TRIAL
    void SaveTimeTrialProgress() {
        if (!timeTrialCompletionPending || !modSave.Ready()) return;
        const ULONGLONG now = GetTickCount64();
        if (now < timeTrialSaveRetryAt) return;
        std::string error;
        if (!modSave.Set("TopGearFullCircuit_10000_Completed", "1", error) ||
            !modSave.Set("TopGearFullCircuit_10000_LastTimeMs", std::to_string(timeTrialElapsedMs), error)) {
            timeTrialSaveRetryAt = now + 5000;
            api->log(mod, ("error: mod save time-trial completion: " + error).c_str());
            return;
        }
        timeTrialCompletionPending = false;
        timeTrialSaveRetryAt = 0;
        api->log(mod, ("mod save " + modSave.Path() +
            ": TopGearFullCircuit_10000_Completed=1, TopGearFullCircuit_10000_LastTimeMs=" +
            std::to_string(timeTrialElapsedMs)).c_str());
    }
    void UpdateTimeTrial() {
        if (track != 10000) return;
        TrackPlayer::Car car;
        TrackLive::CarState current;
        std::string error;
        if (!owners.CaptureCar(car, current, error)) {
            timeTrial.ResetSample();
            if (!timeTrialPositionWarningLogged) {
                api->log(mod, ("warning: custom time-trial position unavailable: " + error).c_str());
                timeTrialPositionWarningLogged = true;
            }
            return;
        }
        if (timeTrialPositionWarningLogged) {
            api->log(mod, "custom time-trial position capture recovered");
            timeTrialPositionWarningLogged = false;
        }
        const ULONGLONG now = GetTickCount64();
        const auto update = timeTrial.Sample(current.pose.position[0], current.pose.position[1],
                                             current.pose.position[2], now);
        if (now >= timeTrialPositionLogAt) {
            const TrackTimeTrial::Point position = {
                current.pose.position[0], current.pose.position[1], current.pose.position[2]};
            const char* phase = timeTrial.CurrentPhase() == TrackTimeTrial::Phase::Running ? "running" :
                timeTrial.CurrentPhase() == TrackTimeTrial::Phase::Complete ? "complete" : "waiting";
            const TrackTimeTrial::Point target = timeTrial.NextTarget();
            api->log(mod, ("time-trial sample phase=" + std::string(phase) +
                " position=(" + std::to_string(position.x) + "," + std::to_string(position.y) + "," +
                std::to_string(position.z) + ") checkpoints=" +
                std::to_string(timeTrial.CheckpointsPassed()) + "/" +
                std::to_string(TrackTimeTrial::CheckpointCount()) + " next_target_distance=" +
                std::to_string(TrackTimeTrial::Distance(position, target))).c_str());
            timeTrialPositionLogAt = now + 10000;
        }
        if (update.started)
            api->log(mod, "Top Gear time attack started; pass the ordered checkpoints to the finish");
        if (update.checkpointPassed)
            api->log(mod, ("Top Gear time-attack checkpoint " +
                std::to_string(update.checkpointsPassed) + "/" +
                std::to_string(TrackTimeTrial::CheckpointCount())).c_str());
        if (update.completed) {
            timeTrialElapsedMs = update.elapsedMs;
            timeTrialCompletionPending = true;
            api->log(mod, ("Top Gear time attack finished in " +
                std::to_string(timeTrialElapsedMs) + " ms").c_str());
        }
    }
#endif
    bool InstallBucketListProgressHook(std::string& error) {
        const unsigned char writerSignature[] = {
            0x40,0x55,0x53,0x56,0x57,0x41,0x56,0x48,0x8d,0xac,0x24,0x60,0xff,0xff,0xff,0x48,0x81,0xec,0xa0,0x01,0x00,0x00
        };
        const unsigned char updateSiteSignature[] = {0x90,0x48,0x8b,0x8d,0xd8,0x00,0x00,0x00};
        unsigned char actualWriter[sizeof writerSignature] = {};
        unsigned char actualSite[sizeof updateSiteSignature] = {};
        if (!TrackOwnership::Read(base + 0x4431f0, actualWriter, sizeof actualWriter) ||
            memcmp(actualWriter, writerSignature, sizeof actualWriter) ||
            !TrackOwnership::Read(base + TrackBucketList::ProgressUpdateSite, actualSite, sizeof actualSite) ||
            memcmp(actualSite, updateSiteSignature, sizeof actualSite)) {
            error = "native Bucket List progress writer signature is unsupported";
            return false;
        }
        if (!api->hook_instruction ||
            !api->hook_instruction(mod, "TrackLoaderCPS Bucket List custom-save mirror",
                reinterpret_cast<void*>(base + TrackBucketList::ProgressUpdateSite),
                BucketListProgressHook, this)) {
            error = "native Bucket List progress hook was refused";
            return false;
        }
        return true;
    }
    bool GameplayReady(void* pause) const {
        return pause && reinterpret_cast<bool(*)(void*)>(base + 0x963560)(pause);
    }
    // The pause-map background is cosmetic: failures are logged and never block the visit.
    void ApplyPauseMap() {
        if (pauseMapTried || !pauseMap.enabled) return;
        pauseMapTried = true;
        std::string error;
        if (pauseSwap.Apply(base, pauseMap, error)) {
            TrackPauseMap::Hooks::Activate(pauseMap.size, pauseMap.offsetX, pauseMap.offsetZ, pauseMap.zoomNearFraction, track == 10000);
            api->log(mod, ("track " + std::to_string(track) + ": pause map background active").c_str());
        } else
            api->log(mod, ("error: pause map background unavailable: " + error).c_str());
    }
    void RestorePauseMap() {
        TrackPauseMap::Hooks::Deactivate();
        std::string error;
        if (!pauseSwap.Restore(error))
            api->log(mod, ("error: mainland pause map background restoration failed: " + error).c_str());
    }
    bool Dispatch(TrackBinding::Visit& visit) {
        std::string error;
        submissionError.clear();
        bool submitted = bridge.Dispatch(visit, LoadCallback, this, error);
        if (!submitted || !submissionError.empty()) {
            Fail(submissionError.empty() ? error : submissionError);
            return false;
        }
        deadline = GetTickCount64() + 180000;
        return true;
    }
    void RestoreHandOfGod() {
        if (handOfGodCar.Address())
            reinterpret_cast<void(*)(uintptr_t)>(base + (handOfGodWasEnabled ? 0x291040 : 0x290db0))
                (handOfGodCar.Address());
        handOfGodCar.Reset();
        handOfGodWasEnabled = false;
    }
    void UpdateHandOfGod() {
        if (state != State::Driving) {
            RestoreHandOfGod();
            return;
        }
        const auto now = GetTickCount64();
        if (now < nextHandOfGodCheck) return;
        nextHandOfGodCheck = now + 100;
        constexpr unsigned char disable[] = {0xc6, 0x81, 0x95, 0x5b, 0, 0, 0, 0xc3};
        constexpr unsigned char enable[] = {0xc6, 0x81, 0x95, 0x5b, 0, 0, 1, 0xc3};
        unsigned char actual[sizeof disable] = {};
        if (!TrackOwnership::Read(base + 0x290db0, actual, sizeof actual) || memcmp(actual, disable, sizeof actual) ||
            !TrackOwnership::Read(base + 0x291040, actual, sizeof actual) || memcmp(actual, enable, sizeof actual))
            return;
        TrackLive::MapState map;
        std::string error;
        if (!TrackLive::CaptureMap(base, map, error) || !map.Settled() || map.current != track) {
            RestoreHandOfGod();
            return;
        }
        TrackPlayer::Car car;
        if (!owners.ResolveCurrentCar(car, error)) return;
        uintptr_t table = 0;
        unsigned char enabled = 0;
        if (!TrackOwnership::Read(car.Address(), &table, sizeof table) || table != base + TrackLive::CarVtable ||
            !TrackOwnership::Read(car.Address() + 0x5b95, &enabled, sizeof enabled) || enabled > 1)
            return;
        if (handOfGodCar.Address() != car.Address()) {
            RestoreHandOfGod();
            handOfGodWasEnabled = enabled != 0;
            handOfGodCar.Swap(car);
            api->log(mod, ("debug: Hand of God disabled for track " + std::to_string(track)).c_str());
        }
        if (enabled) reinterpret_cast<void(*)(uintptr_t)>(base + 0x290db0)(handOfGodCar.Address());
    }
    void Tick(void* pause, bool canEnter) {
        std::lock_guard<std::mutex> lock(mutex);
#ifdef TRACKLOADER_PLAYER_PROBE
        TrackRaceProbe::Tick(GameplayReady(pause));
#endif
        if (TrackGarageTrace::sampleOffRouteResets) UpdateHandOfGod();
        if (state == State::Unavailable || state == State::Failed) return;
        TrackGarageTrace::Sample(owners);
        if (TrackGarageTrace::sampleOffRouteResets)
            TrackGarageTrace::SampleOffRouteReset(owners, api, mod,
                state == State::Driving, track);
        SaveBucketListProgress();
#ifdef TRACKLOADER_TEST_TIME_TRIAL
        SaveTimeTrialProgress();
#endif
        std::string error;
        if (state == State::Ready) {
            if (!request) return;
            if (!canEnter) {
                RefuseEntry("native mainland free roam is not idle/eligible; try again once it settles");
                return;
            }
            TrackLive::MicroSaveState micro;
            TrackLive::MapState map;
            TrackPlayer::Car car;
            if (!owners.Capture(error) || !owners.CaptureCar(car, departure, error) ||
                !TrackLive::CaptureMap(base, map, error) ||
                !TrackLive::CaptureMicroSave(base, owners.Module(), micro, error)) {
                RefuseEntry(error);
                return;
            }
            if (!map.Settled() || map.current != 542) {
                RefuseEntry("native departure map is not settled mainland; current=" +
                    std::to_string(map.current) + " target=" + std::to_string(map.target) +
                    " pending=" + std::to_string(map.pendingJob));
                return;
            }
            if (saveDuringVisit) {
                saves.PassThrough(false);
                if (!SavesIdle(error)) {
                    owners.Reset();
                    if (WaitForSaves("track entry")) return;
                    request = 0;
                    saveWait = 0;
                    saves.PassThrough(true);
                    detail = "entry refused: native save did not finish: " + error;
                    api->log(mod, ("error: " + detail).c_str());
                    return;
                }
                saveWait = 0;
            } else if (!micro.Idle()) {
                RefuseEntry("native departure microsave job remains pending; job=" +
                    std::to_string(micro.job) + " control=" + std::to_string(micro.control));
                return;
            } else if (!bridge.SessionProfileReady(owners.ProfileAddress(), error)) {
                RefuseEntry(error);
                return;
            }
            request = 0;
            if (timeWeather.enabled) {
                if (!TrackTimeWeather::Capture(base, originalTimeWeather, error)) {
                    RefuseEntry("time/weather preset preflight failed: " + error);
                    return;
                }
                timeWeatherCaptured = true;
                timeWeatherApplied = false;
            }
            mainlandArrival = TrackLive::AirportReturn(departure);
            trackSaving = (saveDuringVisit || saves.TestBypass()) && TrackSaveSanitize::Arm(mainlandArrival.pose);
            if (saves.TestBypass() && !trackSaving) {
                RefuseEntry("mainland save rewrite is unavailable in test mode");
                return;
            }
            char message[512] = {};
            if (!cooperation->acquire(message, sizeof message)) {
                TrackSaveSanitize::Disarm();
                detail = message;
                api->log(mod, message);
                owners.Reset();
                saves.PassThrough(saveDuringVisit);
                return;
            }
            if (!saves.Hold(owners.Module(), owners.ProfileAddress(), 0, 0, error)) {
                Fail(error);
                return;
            }
            api->set_notice(mod, (saves.TestBypass() || trackSaving) ? nullptr : restoreSaving ?
                "Custom tracks: SAVING DISABLED\nSaving resumes after verified mainland return" :
                "Custom tracks: SAVING DISABLED\nDisable track activation and restart to restore saving");
            entry.target = {542, 542, track,
                {arrival.position[0], arrival.position[1], arrival.position[2], 1}, 0};
            entry.pose = arrival;
            entry.lifecycle = lifecycle;
            entry.profile = owners.ProfileAddress();
            state = State::Entering;
            detail = "native entry and streaming pending";
            Dispatch(entry);
            return;
        }
        if (!owners.Validate(error)) { Fail(error); return; }
        auto& visit = state == State::Returning ? returned : entry;
        if (visit.failed) { Fail(visit.error); return; }
        TrackLive::MapState map;
        if (!TrackLive::CaptureMap(base, map, error)) { Fail(error); return; }
        if (state == State::Driving) {
            const auto now = GetTickCount64();
            if (now >= nextLoadObservation) {
                nextLoadObservation = now + 1000;
                std::string load = TrackLive::DescribeLoad(base);
                load += GameplayReady(pause) ? "; gameplay ready" : "; gameplay not ready";
                if (load != lastLoadObservation) {
                    api->log(mod, ("custom visit load state: " + load).c_str());
                    lastLoadObservation = std::move(load);
                }
            }
            const auto nativeHomespace = [this](int id) {
                return id == 308 || (track == 10000 && id == 310);
            };
            // The native homespace flow owns both legs of this temporary swap.
            if ((map.current == track && nativeHomespace(map.target)) ||
                (nativeHomespace(map.current) && (map.target == map.current || map.target == track))) {
                if (!inHomespace) {
                    inHomespace = true;
                    saves.PassThrough(false);
                    RestorePauseMap();
                    pauseMapTried = false;
                    api->log(mod, ("custom visit suspended for native homespace " +
                                   std::to_string(map.current == track ? map.target : map.current)).c_str());
                }
                return;
            }
            if (inHomespace && map.Settled() && map.current == track) {
                inHomespace = false;
                saves.PassThrough(trackSaving);
                api->log(mod, "custom visit resumed after native homespace");
            }
            if (!map.Settled() || map.current != track) {
                std::string message = "native custom map changed outside the owned visit";
                if (timeWeatherApplied && map.Settled() && map.current == 542) {
                    std::string restoreError;
                    if (TrackTimeWeather::Restore(base, originalTimeWeather, restoreError)) {
                        timeWeatherApplied = false;
                        timeWeatherCaptured = false;
                    } else {
                        message += "; time/weather restoration failed: " + restoreError;
                    }
                }
                Fail(message);
                return;
            }
#ifdef TRACKLOADER_TEST_TIME_TRIAL
            UpdateTimeTrial();
#endif
            if (timeWeather.enabled) {
                if (!timeWeatherCaptured) {
                    Fail("time/weather preset has no captured mainland state");
                    return;
                }
                if (!timeWeatherApplied) {
                    if (!TrackTimeWeather::Apply(base, timeWeather, error)) {
                        std::string restoreError;
                        if (!TrackTimeWeather::Restore(base, originalTimeWeather, restoreError))
                            error += "; original time/weather restoration failed: " + restoreError;
                        Fail("time/weather preset failed: " + error);
                        return;
                    }
                    timeWeatherApplied = true;
                    detail = "native custom map ready; entry time/weather preset active";
                    api->log(mod, ("track " + std::to_string(track) + ": " + detail).c_str());
                } else if (!TrackTimeWeather::HoldPreset(base, timeWeather, error)) {
                    std::string restoreError;
                    if (!TrackTimeWeather::Restore(base, originalTimeWeather, restoreError))
                        error += "; original time/weather restoration failed: " + restoreError;
                    else timeWeatherApplied = false;
                    Fail("time/weather hold failed: " + error);
                    return;
                }
            }
            ApplyPauseMap();
            if (!request) return;
            if (trackSaving) {
                saves.PassThrough(false);
                if (!SavesIdle(error) && WaitForSaves("mainland return")) return;
                saveWait = 0;
            }
            request = 0;
            RestorePauseMap();
            if (timeWeatherApplied && !TrackTimeWeather::ReleaseForReturn(base, error)) {
                std::string message = "could not release time/weather preset for mainland return: " + error;
                std::string restoreError;
                if (TrackTimeWeather::Restore(base, originalTimeWeather, restoreError)) {
                    timeWeatherApplied = false;
                } else {
                    message += "; original time/weather restoration failed: " + restoreError;
                }
                Fail(message);
                return;
            }
            returned.target = {track, 542, 542,
                {mainlandArrival.pose.position[0], mainlandArrival.pose.position[1], mainlandArrival.pose.position[2], 1}, 0};
            returned.pose = mainlandArrival.pose;
            returned.lifecycle = lifecycle;
            returned.profile = owners.ProfileAddress();
            airportCorrectionAttempted = false;
            airportRestoreLogged = false;
            state = State::Returning;
            detail = "native mainland transition and pose restoration pending";
            Dispatch(returned);
            return;
        }
        if (GetTickCount64() >= deadline) {
            Fail("native transition timed out: " + detail + " (" + TrackLive::DescribeLoad(base) +
                 " launched=" + std::to_string(visit.launched) + " swaps=" + std::to_string(visit.swaps) +
                 " restores=" + std::to_string(visit.restores) + ")");
            return;
        }
        if (state == State::Returning && visit.restores == 1 && !airportRestoreLogged) {
            airportRestoreLogged = true;
            TrackPlayer::Car restoredCar;
            TrackLive::CarState restored;
            std::string poseError;
            if (owners.CaptureCar(restoredCar, restored, poseError)) {
                const auto& live = restored.pose.position;
                const auto& requested = returned.pose.position;
                api->log(mod, ("Airport restore: live position=(" +
                    std::to_string(live[0]) + ", " + std::to_string(live[1]) + ", " +
                    std::to_string(live[2]) + "); requested=(" +
                    std::to_string(requested[0]) + ", " + std::to_string(requested[1]) + ", " +
                    std::to_string(requested[2]) + ")").c_str());
            } else {
                api->log(mod, ("Airport restore: live position unavailable: " + poseError).c_str());
            }
        }
        if (!map.Settled() || map.current != visit.target.targetTrack ||
            !visit.launched || visit.swaps != 1 || visit.restores != 1 || !GameplayReady(pause)) return;
        TrackPlayer::Car car;
        TrackLive::CarState current;
        if (!owners.CaptureCar(car, current, error)) { detail = error; return; }
        if (state == State::Entering) {
            if (!bridge.FinishEntry(entry, map.current, true, true, error)) { detail = error; return; }
            loader.ReleaseReceipt();
            state = State::Driving;
            detail = "native custom map/car/flow ready; rendering and driving require in-game observation";
            api->log(mod, ("track " + std::to_string(track) + ": " + detail).c_str());
#ifdef TRACKLOADER_TEST_TIME_TRIAL
            if (track == 10000) {
                timeTrial.Reset();
                timeTrialPositionWarningLogged = false;
                timeTrialPositionLogAt = 0;
                api->log(mod, ("Top Gear full-circuit time attack armed: start/finish at the native route start; " +
                    std::to_string(TrackTimeTrial::CheckpointCount()) + " ordered checkpoints; zero AI").c_str());
            }
#endif
            MarkVisited();
            if (trackSaving) {
                saves.PassThrough(true);
                api->log(mod, ("track " + std::to_string(track) +
                    ": native saving enabled; saves resume at the mainland Airport (swap track seen=" +
                    std::to_string(TrackSaveSanitize::Track()) + ")").c_str());
            }
        } else {
            if (returned.usedRequestFallback && !airportCorrectionAttempted &&
                !TrackLive::VerifyReturn(mainlandArrival, current, map, error) &&
                bridge.ReturnComplete(returned, error) && saves.Held()) {
                airportCorrectionAttempted = true;
                const auto& position = current.pose.position;
                api->log(mod, ("Airport recovery: observed player position (" +
                    std::to_string(position[0]) + ", " + std::to_string(position[1]) + ", " +
                    std::to_string(position[2]) + ")").c_str());
                if (TrackLive::RestoreAirportPose(base, current, mainlandArrival)) {
                    detail = "Airport recovery pose applied; awaiting live verification";
                    api->log(mod, detail.c_str());
                    return;
                }
                api->log(mod, "Airport recovery native pose routine unavailable");
            }
            if (timeWeatherApplied) {
                if (!TrackTimeWeather::Restore(base, originalTimeWeather, error)) {
                    detail = "time/weather restoration failed after mainland arrival: " + error;
                    return;
                }
                timeWeatherApplied = false;
            }
            bool finished = false;
            if (restoreSaving) {
                TrackSave::ReturnState observed = {owners.Module(), owners.ProfileAddress(),
                    0, 0, 0, 0, 0, true, false, false};
                finished = bridge.FinishReturnObserved(returned, mainlandArrival, car.Address(),
                                                       observed, error, true);
            } else {
                finished = bridge.FinishSessionReturnObserved(returned, mainlandArrival, car.Address(),
                                                              owners.Module(), true, error);
            }
            if (!finished) {
                detail = error;
                return;
            }
            loader.ReleaseReceipt();
            char message[512] = {};
            if (!cooperation->release(message, sizeof message)) { Fail(message); return; }
            owners.Reset();
            ResetVisit(entry);
            ResetVisit(returned);
            departure = {};
            mainlandArrival = {};
            timeWeather = {};
            originalTimeWeather = {};
            timeWeatherCaptured = false;
            timeWeatherApplied = false;
            pauseMap = {};
            pauseMapTried = false;
            TrackSaveSanitize::Disarm();
            trackSaving = false;
            state = State::Ready;
            saves.PassThrough(saveDuringVisit);
            api->log(mod, ("save sanitizer: LastTrackVisited rewrites=" + std::to_string(TrackSaveSanitize::Rewrites()) +
                " pose reads=" + std::to_string(TrackSaveSanitize::Poses()) +
                " native saves passed=" + std::to_string(saves.Passed())).c_str());
            detail = (saves.TestBypass() || saveDuringVisit) ? "mainland Airport arrival verified; saving enabled; repeat entry ready" :
                restoreSaving ?
                "mainland Airport arrival verified; saving enabled; repeat entry ready; career changes not audited" :
                "mainland Airport arrival verified; repeat entry ready; saving disabled until game restart";
            api->set_notice(mod, (saves.TestBypass() || restoreSaving) ? nullptr : "Custom tracks: SAVING DISABLED\nDisable track activation and restart to restore saving");
            api->log(mod, detail.c_str());
        }
    }
public:
    bool Protect(const FH2ModApi* platform, FH2Mod* owner, uintptr_t image, std::string& error, bool testBypass = false) {
        std::lock_guard<std::mutex> lock(mutex);
        if (state != State::Unavailable || api || !platform || !owner || !image) {
            error = "experimental native protection services unavailable or already initialized";
            return false;
        }
        api = platform;
        mod = owner;
        base = image;
        saves.SetTestBypass(testBypass);
        const unsigned char signature[] = {0x48,0x89,0x5c,0x24,0x08,0x48,0x89,0x74,0x24,0x10};
        unsigned char actual[sizeof signature] = {};
        if (!TrackOwnership::Read(base + 0x963560, actual, sizeof actual) ||
            memcmp(actual, signature, sizeof actual)) {
            error = "unsupported native gameplay readiness signature";
            Fail(error);
            return false;
        }
        std::string bucketListError;
        if (!InstallBucketListProgressHook(bucketListError))
            api->log(mod, ("warning: custom Bucket List progress mirror unavailable: " + bucketListError).c_str());
        if (!owners.Initialize(base, error) || !loader.Initialize(base, error) ||
            !flows.Initialize(base, error) ||
            !bridge.SetGroupPreparation(PrepareGroupCallback, this, error) ||
            !bridge.Install(api, mod, base, error)) {
            Fail(error);
            return false;
        }
        TrackSaveSanitize::Install(api, mod, base);
        if (!bridge.Enable(error, true)) {
            Fail(error);
            return false;
        }
        if (!bridge.SessionProtectionActive()) {
            error = "native session protection did not become active";
            Fail(error);
            return false;
        }
        detail = testBypass ? "test mode: native save blocking bypassed" : "early native protection active; pack validation/publication pending; saving disabled until restart";
        api->log(mod, detail.c_str());
        return true;
    }
    // Log-only probes and pause-map hooks are only needed in-game; enabling them after startup keeps
    // their per-hook thread pauses out of the window before the title screen loads the profile.
    void EnableDeferredHooks() {
        {
            std::lock_guard<std::mutex> lock(mutex);
            if (deferredHooks || !api || !bridge.SessionProtectionActive()) return;
            deferredHooks = true;
        }
        TrackPauseMap::Hooks::Install(api, mod, base);
        bridge.InstallPowerLapOptions();
        bridge.InstallPowerLapTitle();
        bridge.InstallPowerLapName();
#ifdef TRACKLOADER_PLAYER_PROBE
        TrackRaceProbe::Install(api, mod, base);
#endif
        if (!TrackDiag::InstallPresentationUnloadGuard(api, mod, base))
            api->log(mod, "warning: unloaded presentation table guard registration failed");
        TrackDiag::Install(api, mod, base);
        if (!api->enable_hooks(mod, nullptr))
            api->log(mod, "error: some diagnostic or pause map hooks could not be enabled; travel and saving are unaffected");
    }
    bool Initialize(const FH2ModApi* platform, FH2Mod* owner, uintptr_t image,
                    const TrackVisit::Api* services, int id, const TrackPose::Pose& pose,
                    std::string& error, bool restoreSavingOnReturn = false,
                    const TrackLifecycle::Names& names = {}, bool saveDuringTrackVisit = false,
                    const std::vector<int>& detectedTrackIds = {}) {
        std::lock_guard<std::mutex> lock(mutex);
        if (state != State::Unavailable || api != platform || mod != owner || base != image ||
            !bridge.SessionProtectionActive() ||
            !services || services->size < sizeof *services || !services->attach ||
            !services->acquire || !services->release || !services->held ||
            id < 10000 || !TrackPose::Valid(pose) || !TrackLifecycle::Valid(names.group)) {
            error = "experimental native protection/visit cooperation is unavailable or invalid";
            return false;
        }
        cooperation = services;
        track = id;
        arrival = pose;
        lifecycle = names;
        saveDuringVisit = saveDuringTrackVisit;
        restoreSaving = saves.TestBypass() || restoreSavingOnReturn || saveDuringVisit;
        TrackVisit::Client client{sizeof client, this, TickCallback
#ifdef TRACKLOADER_STANDALONE
            , [](void* user) {
                const auto self = static_cast<Driver*>(user);
                std::lock_guard<std::mutex> lock(self->mutex);
                return self->state == State::Driving;
            }
#endif
        };
        char message[512] = {};
        if (!cooperation->attach(&client, message, sizeof message)) {
            error = message;
            Fail(error);
            return false;
        }
        state = State::Ready;
        std::string saveError;
        if (!modSave.Open(api->azimuth_dir ? api->azimuth_dir : L"", saveError) ||
            !modSave.InitializeTracks(detectedTrackIds, saveError))
            api->log(mod, ("error: mod save unavailable: " + saveError).c_str());
        else api->log(mod, ("mod save " + modSave.Path() + " (user " + modSave.User() + "): initialized FirstVisit entries for " +
                            std::to_string(detectedTrackIds.size()) + " detected tracks").c_str());
        if (saveDuringVisit) {
            saves.PassThrough(true);
            api->set_notice(mod, nullptr);
        }
        detail = saves.TestBypass() ? "native entry ready; test mode bypasses native save blocking" :
            saveDuringVisit ? (TrackSaveSanitize::Installed() ?
            "native entry ready; saving enabled on mainland and custom tracks (track saves resume at the mainland Airport)" :
            "native entry ready; saving enabled on mainland; save sanitizer unavailable, so saving pauses on custom tracks") :
            restoreSaving ?
            "native entry ready; saving disabled until verified mainland return; career changes not audited" :
            "native entry ready; all profile saving disabled until restart";
        api->log(mod, detail.c_str());
        return true;
    }
    bool Queue(bool returning, std::string& error) {
        std::lock_guard<std::mutex> lock(mutex);
        if (request || inHomespace || state != (returning ? State::Driving : State::Ready)) {
            error = "experimental command refused: " + detail;
            return false;
        }
        request = returning ? 2 : 1;
        return true;
    }
    bool QueueEntry(int id, const TrackPose::Pose& pose, const TrackLifecycle::Names& names,
                    bool restoreSavingOnReturn, const TrackTimeWeather::Preset& preset,
                    const TrackPauseMap::Preset& pause, std::string& error, bool saveDuringTrackVisit = false) {
        std::lock_guard<std::mutex> lock(mutex);
        if (request || state != State::Ready || id < 10000 ||
            !TrackPose::Valid(pose) || !TrackLifecycle::Valid(names.group) || !preset.Valid() || !pause.Valid()) {
            error = "track entry refused: " + detail;
            return false;
        }
        if (preset.enabled && !TrackTimeWeather::Supported(base, error)) return false;
        track = id;
        arrival = pose;
        lifecycle = names;
        saveDuringVisit = saveDuringTrackVisit;
        restoreSaving = saves.TestBypass() || restoreSavingOnReturn || saveDuringVisit;
        timeWeather = preset;
        inHomespace = false;
        nextLoadObservation = 0;
        lastLoadObservation.clear();
        pauseMap = pause;
        pauseMapTried = false;
        request = 1;
        return true;
    }
    std::string Status() const {
        std::lock_guard<std::mutex> lock(mutex);
        return detail;
    }
    bool InCustomTrack() const {
        std::lock_guard<std::mutex> lock(mutex);
        return state == State::Driving && !inHomespace;
    }
};
}
