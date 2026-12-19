#include "..\TrackLoaderCPS.cpp"
#include <cassert>
#include <filesystem>
#include <fstream>
#include <map>

static HANDLE modsReady, preparationStarted, releasePreparation, finished, codeRequested;
static DWORD initThread;
static unsigned sqlCalls, snapshots;
static FH2Page page, travelPage;
static std::vector<std::string> travelRows;
static int travelHint = -1;
static bool officialPlatform;
static const void* runtimeOwner;
static std::atomic<unsigned> files{0};
static std::map<std::string, std::string> translations;

static FH2Mod* Register(const FH2ModInfo* info) {
    assert(!strcmp(info->version, TRACKLOADER_VERSION));
    return reinterpret_cast<FH2Mod*>(&page);
}
static void TestLog(FH2Mod*, const char* text) {
    if (strstr(text, "platform mods ready; starting deferred")) {
        SetEvent(preparationStarted);
        assert(WaitForSingleObject(releasePreparation, 10000) == WAIT_OBJECT_0);
    }
    if (!strcmp(text, "track preparation worker finished"))
        SetEvent(finished);
}
static int WaitMods(uint32_t timeout) {
    assert(GetCurrentThreadId() != initThread);
    return WaitForSingleObject(modsReady, timeout) == WAIT_OBJECT_0;
}
static void* WaitCode(uint32_t timeout) {
    if (!timeout) return nullptr;
    assert(timeout == INFINITE && GetCurrentThreadId() != initThread);
    SetEvent(codeRequested);
    assert(WaitForSingleObject(releasePreparation, 10000) == WAIT_OBJECT_0);
    return nullptr;
}
static int AddPage(FH2Mod*, const FH2Page* value) {
    if (!strcmp(value->key, "Travel")) travelPage = *value;
    else page = *value;
    return 1;
}
static int SetRows(FH2Mod*, const char* key, const FH2PageRow* rows, uint32_t count) {
    assert(!strcmp(key, "Travel"));
    travelRows.clear();
    for (uint32_t i = 0; i < count; ++i)
        travelRows.emplace_back(rows[i].key ? rows[i].key : "");
    return 1;
}
static int SetHints(FH2Mod*, const char* key, const char* const*, uint32_t count) {
    assert(!strcmp(key, "Travel") && count == 2);
    return 1;
}
static int ShowHint(FH2Mod*, const char* key, int index, uint32_t) {
    assert(!strcmp(key, "Travel"));
    travelHint = index;
    return 1;
}
static int AddTranslation(FH2Mod*, const char* locale, const char* text, size_t size) {
    assert(translations.emplace(locale, std::string(text, size)).second);
    return 1;
}
static int SetXaml(FH2Mod*, const char*, const char*, const char* text, const char*) {
    assert(strstr(text, "Storm Island"));
    return officialPlatform ? 0 : 1;
}
static int SetSlot(FH2Mod*, const char*, int, int) { return 1; }
static int GetSlot(FH2Mod*, const char*, int) { return 0; }
static int TileText(FH2Mod*, const char*, const char*) { return officialPlatform ? 0 : 1; }
static int AddCommand(FH2Mod*, const char*, const char*, FH2CommandFn, void*) { return 1; }
static void Sql(FH2Mod*, const char*) { assert(GetCurrentThreadId() == initThread); ++sqlCalls; }
static void ApplyDatabase(FH2Mod*) { assert(false); }
static int Snapshot(FH2Mod*, const char*, uint32_t) {
    assert(GetCurrentThreadId() == initThread);
    ++snapshots;
    return 1;
}
static int SetFile(FH2Mod*, const char*, const void*, size_t) { ++files; return 1; }
static void ClearFile(FH2Mod*, const char*) { assert(false); }
static void Notice(FH2Mod*, const char*) {}
static const void* Interface(const char*, uint32_t) { return runtimeOwner; }
static void PublishInterface(FH2Mod*, const char*, uint32_t, const void* value) { runtimeOwner = value; }
static std::string Call(const char* command, const char* args = "") {
    char reply[1024] = {};
    Commands(nullptr, command, args, reply, sizeof reply);
    return reply;
}

int wmain(int argc, wchar_t** argv) {
    assert(argc == 2 || argc == 3);
    const bool installed = argc == 3;
    officialPlatform = !wcscmp(argv[1], L"official");
    const bool probes = !wcscmp(argv[1], L"probes");
    const bool armed = installed || probes || !wcscmp(argv[1], L"armed");
    wchar_t temp[MAX_PATH], filename[MAX_PATH];
    assert(GetTempPathW(MAX_PATH, temp));
    assert(GetTempFileNameW(temp, L"tls", 0, filename));
    assert(DeleteFileW(filename));
    const std::filesystem::path root(filename);
    const auto pack = root / L"fh2-mods" / L"TrackPacks" / L"Test";
    assert(std::filesystem::create_directories(pack));
    if (probes) {
        std::ofstream file(root / L"fh2-mods" / L"TrackLoader.ini");
        file << "[Debug]\nPROBES=1\n";
    }
    const auto sqlPath = pack / L"registration.sql";
    { std::ofstream file(sqlPath); file << "SELECT 1;\n"; }
    std::string digest, error;
    {
        TrackMedia::MappedFile sql;
        assert(sql.Open(sqlPath.wstring(), error));
        assert(TrackMedia::Sha256(sql, digest, error));
    }
    const auto manifest = pack / L"track.ini";
    {
        std::ofstream file(manifest);
        file << "[Track]\nId=10000\nName=Test track\nReason=Test fixture\nState=experimental\n"
             << "[LocalDLC]\nFormat=1\nEnvironmentId=10000\nMediaName=TestTrack\n"
             << "Delivery=mod-managed\nRegistration=registration.sql\n"
             << "[Experimental]\nEnabled=" << (armed ? 1 : 0)
             << "\nSaveDuringVisit=1\nRegistrationSha256=" << digest << "\n";
    }
    modsReady = CreateEventW(nullptr, TRUE, FALSE, nullptr);
    preparationStarted = CreateEventW(nullptr, TRUE, FALSE, nullptr);
    releasePreparation = CreateEventW(nullptr, TRUE, FALSE, nullptr);
    finished = CreateEventW(nullptr, TRUE, FALSE, nullptr);
    codeRequested = CreateEventW(nullptr, TRUE, FALSE, nullptr);
    assert(modsReady && preparationStarted && releasePreparation && finished && codeRequested);
    const std::wstring runtime = installed ? argv[2] : root.wstring();
    const std::wstring mount = root.wstring();
    FH2ModApi api = {};
    api.size = sizeof api;
    api.api_version = officialPlatform ? 14 : 12;
    api.azimuth_dir = runtime.c_str();
    api.game_dir = mount.c_str();
    api.register_mod = Register;
    api.log = TestLog;
    api.add_page = AddPage;
    api.set_page_rows = SetRows;
    api.set_page_hints = SetHints;
    api.show_page_hint = ShowHint;
    api.add_translation = AddTranslation;
    api.set_page_xaml = SetXaml;
    api.set_page_slot = SetSlot;
    api.get_page_slot = GetSlot;
    api.set_page_tile_text = TileText;
    api.add_command = AddCommand;
    api.add_sql = Sql;
    api.apply_database = ApplyDatabase;
    api.request_save_snapshot = Snapshot;
    api.set_file = SetFile;
    api.clear_file = ClearFile;
    api.set_notice = Notice;
    api.wait_for_mods = WaitMods;
    api.wait_for_code = WaitCode;
    api.get_interface = Interface;
    api.publish_interface = PublishInterface;
    api.size = 0x24f;
    assert(fh2mod_init(&api) == 0);
    assert(translations.empty());
    api.size = 0x250;
    initThread = GetCurrentThreadId();
    const auto start = GetTickCount64();
    assert(fh2mod_init(&api) == 0);
#ifdef TRACKLOADER_PLAYER_PROBE
    if (!installed) assert(TrackRaceProbe::enabled == probes);
#endif
    assert(GetTickCount64() - start < 1000);
    struct Labels { const char* locale; const char* title; const char* mainland; };
    const Labels labels[] = {
        {"pl", u8"TRASY", u8"WRÓĆ NA KONTYNENT"},
        {"pt-BR", u8"PISTAS", u8"VOLTAR AO CONTINENTE"},
        {"de", u8"STRECKEN", u8"ZURÜCK ZUM FESTLAND"},
        {"fr", u8"CIRCUITS", u8"RETOUR AU CONTINENT"},
        {"es-ES", u8"CIRCUITOS", u8"VOLVER AL CONTINENTE"},
        {"es-MX", u8"CIRCUITOS", u8"VOLVER AL CONTINENTE"},
        {"it", u8"CIRCUITI", u8"TORNA SULLA TERRAFERMA"},
        {"ja", u8"コース", u8"本土に戻る"},
        {"ko", u8"트랙", u8"본토로 돌아가기"},
        {"zh-Hant", u8"賽道", u8"返回本島"},
        {"cs", u8"TRATĚ", u8"ZPĚT NA PEVNINU"},
        {"hu", u8"PÁLYÁK", u8"VISSZA A SZÁRAZFÖLDRE"},
        {"ru", u8"ТРАССЫ", u8"НА МАТЕРИК"},
        {"nl", u8"PARCOURS", u8"TERUG NAAR HET VASTELAND"},
    };
    assert(translations.size() == sizeof(labels) / sizeof(labels[0]));
    for (const auto& label : labels) {
        const auto& po = translations.at(label.locale);
        assert(po.find(std::string("msgctxt \"title\"\nmsgid \"TRACKS\"\nmsgstr \"") +
                       label.title + "\"") != std::string::npos);
        assert(po.find(std::string("msgctxt \"mainland\"\nmsgid \"RETURN TO MAINLAND\"\nmsgstr \"") +
                       label.mainland + "\"") != std::string::npos);
    }
    assert(!strcmp(page.title, "TRACKS"));
    assert(travelPage.on_open && travelPage.on_select && !travelPage.tile);
    travelPage.on_open(nullptr, "Travel");
    assert(travelRows.size() == 1 && travelRows[0].empty());
    travelPage.on_select(nullptr, "Travel", "track_10000");
    assert(travelHint == 1);
    assert(!strcmp(BrowserTileTitle(nullptr, nullptr), "TRACKS"));
    assert(TrackBrowser::Content({}).find("Text=\"TRACKS\"") != std::string::npos);
    assert(sqlCalls == (armed ? 1u : 0u));
    const bool savesDuringVisit = installed ?
        GetPrivateProfileIntW(L"Experimental", L"SaveDuringVisit", 0, g_earlyRegistrations.front().manifest.c_str()) == 1 :
        armed;
    assert(snapshots == (savesDuringVisit ? 1u : 0u));
    const unsigned earlyFiles = files.load();
    assert(!g_catalogReady.load() && earlyFiles == (installed ? 3u : 0u));
    assert(WaitForSingleObject(preparationStarted, 0) == WAIT_TIMEOUT);
    if (armed) assert(WaitForSingleObject(codeRequested, 1000) == WAIT_OBJECT_0);
    else assert(WaitForSingleObject(codeRequested, 0) == WAIT_TIMEOUT);
    assert(Call("travel", "10000").find("preparing tracks") != std::string::npos);
    SetEvent(modsReady);
    assert(WaitForSingleObject(preparationStarted, 1000) == WAIT_OBJECT_0);
    const auto browserStart = GetTickCount64();
    page.on_open(nullptr, "Tracks");
    assert(page.on_button(nullptr, "Tracks", FH2_BUTTON_A) == FH2_PAGE_HANDLED);
    assert(GetTickCount64() - browserStart < 1000);
    assert(Call("list").find("preparing tracks") != std::string::npos);
    assert(!g_catalogReady.load() && files == earlyFiles);
    SetEvent(releasePreparation);
    assert(WaitForSingleObject(finished, installed ? 60000 : 10000) == WAIT_OBJECT_0);
    assert(g_catalogReady.load() && !g_runtimeReady.load());
    assert(Call("travel", "10000").find("error:") == 0);
    if (installed) {
        assert(g_tracks.size() == 1 && g_tracks[0].experimental);
        assert(g_tracks[0].media && g_tracks[0].visit && files >= 60);
        assert(!g_protectionThread);
        printf("Installed pack: %u verified media publications; no live game or Mount writes.\n", files.load());
    } else if (armed) {
        assert(files == 0);
        assert(g_tracks.empty());
        assert(WaitForSingleObject(g_protectionThread, 1000) == WAIT_OBJECT_0);
        CloseHandle(g_protectionThread);
        g_protectionThread = nullptr;
    } else {
        assert(files == 0);
        assert(g_tracks.size() == 1 && !g_tracks[0].experimental);
        assert(Call("list").find("Track activation disabled") != std::string::npos);
        travelPage.on_open(nullptr, "Travel");
        assert(travelRows.size() == 1 && travelRows[0] == "track_10000");
    }
    assert(std::filesystem::remove(manifest));
    assert(std::filesystem::remove(sqlPath));
    assert(std::filesystem::remove(pack));
    assert(std::filesystem::remove(pack.parent_path()));
    if (probes) assert(std::filesystem::remove(root / L"fh2-mods" / L"TrackLoader.ini"));
    assert(std::filesystem::remove(root / L"fh2-mods"));
    assert(std::filesystem::remove(root));
    puts("Deferred startup: fast init, early SQL/snapshot/protection, nonblocking UI, fail-closed travel passed.");
}
