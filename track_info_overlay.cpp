#include "../FH2-Mod-Platform-TrackLoader-2.9.0/include/fh2mod.h"
#include <d3d11.h>
#include <dxgi1_2.h>
#include <cstring>

#pragma comment(lib, "d3d11.lib")
#pragma comment(lib, "user32.lib")
#pragma comment(lib, "gdi32.lib")

#include <windows.h>

#include <atomic>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <mutex>
#include <string>
#include <utility>

extern "C" IMAGE_DOS_HEADER __ImageBase;

namespace {

constexpr char kSettingKey[] = "TrackInfoEnabled";
constexpr UINT_PTR kTimerId = 1;
constexpr UINT kRefreshMs = 33;
constexpr int kWindowWidth = 500;
constexpr int kWindowHeight = 111;
constexpr std::uintptr_t kHudHookRva = 0x783E67;
constexpr std::uintptr_t kHudCarOffset = 0xE8;
constexpr std::uintptr_t kCarStateOffset = 0x4C08;
constexpr std::uintptr_t kPositionOffset = 0xEF0;
constexpr std::uintptr_t kWorldRootRva = 0x34ABA60;
constexpr std::uintptr_t kTrackManagerRva = 0x365AD70;

struct Telemetry {
    ULONGLONG sampledAt = 0;
    bool trackValid = false;
    int trackId = -1;
    bool trackSettled = false;
    bool positionValid = false;
    float position[3] = {};
    bool timeValid = false;
    unsigned gameTimeSeconds = 0;
};

const FH2ModApi* g_api = nullptr;
FH2Mod* g_mod = nullptr;
std::uintptr_t g_gameBase = 0;
std::atomic<bool> g_enabled{false};
std::wstring g_iniPath;
std::atomic<HWND> g_fpsWindow{nullptr};
std::atomic<unsigned> g_frames{0};
unsigned g_fps = 0;
ULONGLONG g_fpsSample = 0;
using PresentFn = HRESULT (STDMETHODCALLTYPE*)(IDXGISwapChain*, UINT, UINT);
PresentFn g_present = nullptr;
using Present1Fn = HRESULT (STDMETHODCALLTYPE*)(IDXGISwapChain1*, UINT, UINT, const DXGI_PRESENT_PARAMETERS*);
Present1Fn g_present1 = nullptr;
thread_local bool g_insidePresent1 = false;

void log_message(const char* message);

void record_frame(IDXGISwapChain* chain, UINT flags) {
    const auto hwnd = g_fpsWindow.load(std::memory_order_relaxed);
    if (!hwnd || !g_enabled.load(std::memory_order_relaxed) || (flags & DXGI_PRESENT_TEST)) return;
    DXGI_SWAP_CHAIN_DESC desc{};
    if (FAILED(chain->GetDesc(&desc)) || desc.OutputWindow != hwnd) return;
    g_frames.fetch_add(1, std::memory_order_relaxed);
}
HRESULT STDMETHODCALLTYPE count_present(IDXGISwapChain* chain, UINT sync, UINT flags) {
    if (!g_insidePresent1) record_frame(chain, flags);
    return g_present(chain, sync, flags);
}
HRESULT STDMETHODCALLTYPE count_present1(IDXGISwapChain1* chain, UINT sync, UINT flags,
                                         const DXGI_PRESENT_PARAMETERS* params) {
    record_frame(chain, flags);
    const bool previous = g_insidePresent1;
    g_insidePresent1 = true;
    const HRESULT result = g_present1(chain, sync, flags, params);
    g_insidePresent1 = previous;
    return result;
}
std::atomic<ULONGLONG> g_lastHookSample{0};
std::mutex g_telemetryMutex;
Telemetry g_telemetry;

HWND g_overlayWindow = nullptr;
HWND g_gameWindow = nullptr;
HFONT g_font = nullptr;

void log_message(const char* message) {
    if (g_api && g_mod) g_api->log(g_mod, message);
}

bool read_memory(std::uintptr_t address, void* output, std::size_t size) {
    if (address < 0x10000 || !output || !size ||
        address > UINTPTR_MAX - size) {
        return false;
    }
    SIZE_T bytesRead = 0;
    return ReadProcessMemory(GetCurrentProcess(),
                             reinterpret_cast<const void*>(address),
                             output, size, &bytesRead) && bytesRead == size;
}

bool read_pointer(std::uintptr_t address, std::uintptr_t* output) {
    return read_memory(address, output, sizeof(*output)) && *output >= 0x10000;
}

bool read_game_time(unsigned* seconds) {
    std::uintptr_t world = 0, owner = 0, context = 0, clock = 0;
    float value = 0;
    if (!read_pointer(g_gameBase + kWorldRootRva, &world) ||
        !read_pointer(world + 0x48, &owner) ||
        !read_pointer(owner + 0x98, &context) ||
        !read_pointer(context + 0x480, &clock) ||
        !read_memory(clock + 0x10, &value, sizeof(value)) ||
        !std::isfinite(value) || value < 0 || value > 86401) {
        return false;
    }
    *seconds = static_cast<unsigned>(value) % 86400;
    return true;
}

bool read_track(int* trackId, bool* settled) {
    std::uintptr_t manager = 0;
    int data[4] = {};
    if (!read_pointer(g_gameBase + kTrackManagerRva, &manager) ||
        !read_memory(manager + 8, data, sizeof(data)) || data[0] <= 0) {
        return false;
    }
    *trackId = data[0];
    *settled = data[0] == data[1] && data[3] == 0;
    return true;
}

void hud_hook(FH2Context* context, void*) {
    if (!context || !g_gameBase) return;
    const ULONGLONG now = GetTickCount64();
    ULONGLONG previous = g_lastHookSample.load(std::memory_order_relaxed);
    if (now - previous < 250 ||
        !g_lastHookSample.compare_exchange_strong(previous, now,
                                                  std::memory_order_relaxed)) {
        return;
    }

    Telemetry next;
    next.sampledAt = now;
    next.trackId = -1;
    next.trackValid = read_track(&next.trackId, &next.trackSettled);
    next.timeValid = read_game_time(&next.gameTimeSeconds);

    std::uintptr_t car = 0;
    if (read_pointer(static_cast<std::uintptr_t>(context->rdi) + kHudCarOffset,
                     &car)) {
        std::uintptr_t state = 0;
        if (read_pointer(car + kCarStateOffset, &state) &&
            read_memory(state + kPositionOffset, next.position,
                        sizeof(next.position))) {
            next.positionValid = true;
            for (float coordinate : next.position) {
                if (!std::isfinite(coordinate) || std::fabs(coordinate) > 1000000) {
                    next.positionValid = false;
                    break;
                }
            }
        }
    }

    if (g_telemetryMutex.try_lock()) {
        g_telemetry = next;
        g_telemetryMutex.unlock();
    }
}

const wchar_t* track_name(int id) {
    switch (id) {
    case 542: return L"Anthem (Mainland)";
    case 549: return L"The Island (Storm Island)";
    case 10000: return L"Dunsfold Aerodrome";
    case 10001: return L"Green Hell";
    case 10002: return L"Eboladrome";
    default: return nullptr;
    }
}

bool get_telemetry(Telemetry* output) {
    std::lock_guard<std::mutex> lock(g_telemetryMutex);
    *output = g_telemetry;
    return output->sampledAt != 0 &&
           GetTickCount64() - output->sampledAt <= 1500;
}

BOOL CALLBACK find_game_window(HWND hwnd, LPARAM parameter) {
    DWORD pid = 0;
    GetWindowThreadProcessId(hwnd, &pid);
    if (pid != GetCurrentProcessId() || hwnd == g_overlayWindow ||
        !IsWindowVisible(hwnd) || IsIconic(hwnd)) {
        return TRUE;
    }
    RECT rect{};
    if (!GetClientRect(hwnd, &rect)) return TRUE;
    const int area = (rect.right - rect.left) * (rect.bottom - rect.top);
    auto* best = reinterpret_cast<std::pair<HWND, int>*>(parameter);
    if (area > best->second) {
        best->first = hwnd;
        best->second = area;
    }
    return TRUE;
}

HWND locate_game_window() {
    std::pair<HWND, int> best{nullptr, 0};
    EnumWindows(find_game_window, reinterpret_cast<LPARAM>(&best));
    return best.first;
}

void update_overlay() {
    if (!g_enabled.load(std::memory_order_relaxed)) {
        ShowWindow(g_overlayWindow, SW_HIDE);
        return;
    }

    if (!g_gameWindow || !IsWindow(g_gameWindow) || IsIconic(g_gameWindow)) {
        g_gameWindow = locate_game_window();
    }
    if (!g_gameWindow || IsIconic(g_gameWindow)) {
        ShowWindow(g_overlayWindow, SW_HIDE);
        return;
    }

    g_fpsWindow.store(g_gameWindow, std::memory_order_relaxed);
    const ULONGLONG now = GetTickCount64();
    if (!g_fpsSample || now - g_fpsSample >= 1000) {
        const unsigned frames = g_frames.exchange(0, std::memory_order_relaxed);
        g_fps = g_fpsSample ? static_cast<unsigned>(frames * 1000.0 / (now - g_fpsSample) + 0.5) : 0;
        g_fpsSample = now;
    }

    HWND foreground = GetForegroundWindow();
    DWORD foregroundPid = 0;
    if (foreground) GetWindowThreadProcessId(foreground, &foregroundPid);
    if (foregroundPid != GetCurrentProcessId()) {
        ShowWindow(g_overlayWindow, SW_HIDE);
        return;
    }

    Telemetry telemetry;
    if (!get_telemetry(&telemetry)) {
        ShowWindow(g_overlayWindow, SW_HIDE);
        return;
    }

    RECT client{};
    if (!GetClientRect(g_gameWindow, &client)) {
        ShowWindow(g_overlayWindow, SW_HIDE);
        return;
    }
    POINT origin{client.left, client.top};
    if (!ClientToScreen(g_gameWindow, &origin)) {
        ShowWindow(g_overlayWindow, SW_HIDE);
        return;
    }
    SetWindowPos(g_overlayWindow, HWND_TOPMOST, origin.x + 14, origin.y + 14,
                 kWindowWidth, kWindowHeight, SWP_NOACTIVATE | SWP_SHOWWINDOW);
    InvalidateRect(g_overlayWindow, nullptr, TRUE);
}

LRESULT CALLBACK window_proc(HWND hwnd, UINT message, WPARAM wParam,
                             LPARAM lParam) {
    switch (message) {
    case WM_CREATE:
        g_font = CreateFontW(-16, 0, 0, 0, FW_SEMIBOLD, FALSE, FALSE, FALSE,
                             DEFAULT_CHARSET, OUT_DEFAULT_PRECIS,
                             CLIP_DEFAULT_PRECIS, CLEARTYPE_QUALITY,
                             DEFAULT_PITCH | FF_DONTCARE, L"Segoe UI");
        SetTimer(hwnd, kTimerId, kRefreshMs, nullptr);
        return 0;
    case WM_TIMER:
        if (wParam == kTimerId) update_overlay();
        return 0;
    case WM_ERASEBKGND:
        return 1;
    case WM_PAINT: {
        PAINTSTRUCT paint{};
        HDC dc = BeginPaint(hwnd, &paint);
        RECT rect{};
        GetClientRect(hwnd, &rect);
        FillRect(dc, &rect, static_cast<HBRUSH>(GetStockObject(BLACK_BRUSH)));
        SetBkMode(dc, TRANSPARENT);
        SetTextColor(dc, RGB(245, 248, 255));
        HGDIOBJ oldFont = g_font ? SelectObject(dc, g_font) : nullptr;

        Telemetry telemetry;
        if (g_enabled.load(std::memory_order_relaxed) && get_telemetry(&telemetry)) {
            wchar_t lines[3][192] = {};
            if (!telemetry.trackValid) {
                swprintf_s(lines[0], L"Track: --");
            } else {
                const wchar_t* name = track_name(telemetry.trackId);
                if (name) {
                    swprintf_s(lines[0], L"Track: %s (%d)%s", name,
                               telemetry.trackId,
                               telemetry.trackSettled ? L"" : L" [loading]");
                } else {
                    swprintf_s(lines[0], L"Track ID: %d%s", telemetry.trackId,
                               telemetry.trackSettled ? L"" : L" [loading]");
                }
            }
            if (telemetry.positionValid) {
                swprintf_s(lines[1], L"Position: X %.2f   Y %.2f   Z %.2f",
                           telemetry.position[0], telemetry.position[1],
                           telemetry.position[2]);
            } else {
                swprintf_s(lines[1], L"Position: X ---   Y ---   Z ---");
            }
            if (telemetry.timeValid) {
                const unsigned hours = telemetry.gameTimeSeconds / 3600;
                const unsigned minutes = (telemetry.gameTimeSeconds / 60) % 60;
                swprintf_s(lines[2], L"Game time: %02u:%02u", hours, minutes);
            } else {
                swprintf_s(lines[2], L"Game time: --:--");
            }
            TextOutW(dc, 12, 8, lines[0], static_cast<int>(wcslen(lines[0])));
            TextOutW(dc, 12, 34, lines[1], static_cast<int>(wcslen(lines[1])));
            TextOutW(dc, 12, 60, lines[2], static_cast<int>(wcslen(lines[2])));
            wchar_t fps[32] = L"FPS: --";
            if (g_fps) swprintf_s(fps, L"FPS: %u", g_fps);
            TextOutW(dc, 12, 86, fps, static_cast<int>(wcslen(fps)));
        }

        if (oldFont) SelectObject(dc, oldFont);
        EndPaint(hwnd, &paint);
        return 0;
    }
    case WM_DESTROY:
        KillTimer(hwnd, kTimerId);
        if (g_font) {
            DeleteObject(g_font);
            g_font = nullptr;
        }
        PostQuitMessage(0);
        return 0;
    default:
        return DefWindowProcW(hwnd, message, wParam, lParam);
    }
}

DWORD WINAPI overlay_thread(void*) {
    HINSTANCE instance = reinterpret_cast<HINSTANCE>(&__ImageBase);
    WNDCLASSEXW wc{};
    wc.cbSize = sizeof(wc);
    wc.lpfnWndProc = window_proc;
    wc.hInstance = instance;
    wc.lpszClassName = L"FH2TrackInfoOverlayWindow";
    if (!RegisterClassExW(&wc)) {
        log_message("Could not register the overlay window class.");
        return 1;
    }

    g_overlayWindow = CreateWindowExW(
        WS_EX_LAYERED | WS_EX_TRANSPARENT | WS_EX_TOPMOST |
            WS_EX_NOACTIVATE | WS_EX_TOOLWINDOW,
        wc.lpszClassName, L"FH2 Track Info", WS_POPUP,
        0, 0, kWindowWidth, kWindowHeight, nullptr, nullptr, instance, nullptr);
    if (!g_overlayWindow) {
        UnregisterClassW(wc.lpszClassName, instance);
        log_message("Could not create the overlay window.");
        return 1;
    }
    SetLayeredWindowAttributes(g_overlayWindow, 0, 205, LWA_ALPHA);

    HWND probe = CreateWindowExW(0, L"STATIC", L"", WS_POPUP, 0, 0, 8, 8,
                                  nullptr, nullptr, instance, nullptr);
    DXGI_SWAP_CHAIN_DESC desc{};
    desc.BufferCount = 1;
    desc.BufferDesc.Width = desc.BufferDesc.Height = 8;
    desc.BufferDesc.Format = DXGI_FORMAT_R8G8B8A8_UNORM;
    desc.BufferUsage = DXGI_USAGE_RENDER_TARGET_OUTPUT;
    desc.OutputWindow = probe;
    desc.SampleDesc.Count = 1;
    desc.Windowed = TRUE;
    IDXGISwapChain* chain = nullptr;
    if (probe && SUCCEEDED(D3D11CreateDeviceAndSwapChain(nullptr, D3D_DRIVER_TYPE_HARDWARE, nullptr, 0,
                  nullptr, 0, D3D11_SDK_VERSION, &desc, &chain, nullptr, nullptr, nullptr)) && chain) {
        void* present = (*reinterpret_cast<void***>(chain))[8];
        auto hook = g_api->hook_function(g_mod, "TrackLoader FPS: DXGI Present", present,
                                         reinterpret_cast<void*>(count_present),
                                         reinterpret_cast<void**>(&g_present));
        if (!hook || !g_api->enable_hooks(g_mod, hook))
            log_message("Track info FPS hook unavailable.");
        IDXGISwapChain1* modern = nullptr;
        if (SUCCEEDED(chain->QueryInterface(__uuidof(IDXGISwapChain1), reinterpret_cast<void**>(&modern)))) {
            void* present1 = (*reinterpret_cast<void***>(modern))[22];
            auto hook1 = g_api->hook_function(g_mod, "TrackLoader FPS: DXGI Present1", present1,
                                              reinterpret_cast<void*>(count_present1),
                                              reinterpret_cast<void**>(&g_present1));
            if (!hook1 || !g_api->enable_hooks(g_mod, hook1))
                log_message("Track info FPS Present1 hook unavailable.");
            modern->Release();
        }
        chain->Release();
    } else log_message("Track info FPS could not create a DXGI probe swap chain.");
    if (probe) DestroyWindow(probe);

    MSG message{};
    while (GetMessageW(&message, nullptr, 0, 0) > 0) {
        TranslateMessage(&message);
        DispatchMessageW(&message);
    }
    DestroyWindow(g_overlayWindow);
    g_overlayWindow = nullptr;
    UnregisterClassW(wc.lpszClassName, instance);
    return 0;
}

DWORD WINAPI hook_thread(void*) {
    if (g_api->api_version < 7 || !g_api->wait_for_code ||
        !g_api->hook_instruction || !g_api->enable_hooks) {
        log_message("Instruction hooks are unavailable; update the FH2 Mod Platform.");
        return 1;
    }
    void* base = g_api->wait_for_code(INFINITE);
    if (!base) {
        log_message("Timed out waiting for FH2 code; telemetry hook was not installed.");
        return 1;
    }

    g_gameBase = reinterpret_cast<std::uintptr_t>(base);
    FH2Hook* hook = g_api->hook_instruction(
        g_mod, "TrackInfoOverlay: HUD telemetry",
        reinterpret_cast<void*>(g_gameBase + kHudHookRva), hud_hook, nullptr);
    if (!hook || !g_api->enable_hooks(g_mod, hook)) {
        log_message("Could not install the HUD telemetry hook.");
        return 1;
    }
    log_message("HUD telemetry hook active.");
    return 0;
}

void on_enabled_changed(void*, const char* key, int value) {
    if (!key || std::strcmp(key, kSettingKey) != 0) return;
    g_enabled.store(value != 0, std::memory_order_relaxed);
    if (g_iniPath.empty() ||
        !WritePrivateProfileStringW(L"Overlay", L"Enabled",
                                    value ? L"1" : L"0", g_iniPath.c_str())) {
        log_message("Could not save the overlay setting to TrackLoader.ini.");
    }
}

bool start_thread(LPTHREAD_START_ROUTINE entry, const char* error) {
    HANDLE thread = CreateThread(nullptr, 0, entry, nullptr, 0, nullptr);
    if (!thread) {
        log_message(error);
        return false;
    }
    CloseHandle(thread);
    return true;
}

bool resolve_ini_path() {
    wchar_t path[MAX_PATH] = {};
    const DWORD pathLength = GetModuleFileNameW(
        reinterpret_cast<HMODULE>(&__ImageBase), path,
        static_cast<DWORD>(sizeof(path) / sizeof(path[0])));
    if (pathLength && pathLength < sizeof(path) / sizeof(path[0])) {
        wchar_t* lastSlash = wcsrchr(path, L'\\');
        if (lastSlash) {
            *lastSlash = L'\0';
            g_iniPath = path;
            g_iniPath += L"\\TrackLoader.ini";
            return true;
        }
    }
    if (g_api->azimuth_dir && g_api->azimuth_dir[0]) {
        g_iniPath = g_api->azimuth_dir;
        g_iniPath += L"\\fh2-mods\\TrackLoader.ini";
        return true;
    }
    return false;
}

}  // namespace

void RegisterTrackInfoOverlay(const FH2ModApi* api, FH2Mod* mod) {
    if (!api || !mod || !api->hook_function || !api->enable_hooks) return;
    g_api = api;
    g_mod = mod;
    if (!resolve_ini_path()) {
        log_message("Could not determine the INI path; overlay settings will not persist.");
    }
    const bool enabled = !g_iniPath.empty() &&
        GetPrivateProfileIntW(L"Overlay", L"Enabled", 0,
                              g_iniPath.c_str()) != 0;
    g_enabled.store(enabled, std::memory_order_relaxed);

    if (api->api_version >= 4 && api->add_setting) {
        FH2Setting setting{};
        setting.size = sizeof(setting);
        setting.key = kSettingKey;
        setting.label = "Track info overlay";
        setting.description = "Show track, position, game time and FPS.";
        setting.value = enabled ? 1 : 0;
        setting.on_change = on_enabled_changed;
        if (!api->add_setting(g_mod, &setting)) {
            log_message("Could not add the overlay toggle to the Mods menu.");
        }
    }

    start_thread(overlay_thread, "Could not start the overlay window thread.");
    start_thread(hook_thread, "Could not start the telemetry hook thread.");
    log_message("Built-in track info overlay registered.");
}
