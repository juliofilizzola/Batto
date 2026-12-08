#include <windows.h>
#include <commctrl.h>
#include <shellapi.h>
#include <dwmapi.h>

#include <algorithm>
#include <cwchar>
#include <thread>

#include "app_internal.h"
#include "batto/device_classifier.h"
#include "batto/win/ring.h"
#include "batto/win/system.h"

#pragma comment(lib, "comctl32.lib")
#pragma comment(lib, "dwmapi.lib")
#pragma comment(linker, "/manifestdependency:\"type='win32' name='Microsoft.Windows.Common-Controls' version='6.0.0.0' processorArchitecture='*' publicKeyToken='6595b64144ccf1df' language='*'\"")

namespace batto::win {

AppState* g_app = nullptr;

namespace {

constexpr wchar_t kMutexName[] = L"Local\\BattoBluetoothBatteryTray_Mutex";
constexpr wchar_t kMsgClass[] = L"BattoMessageWindow";
constexpr UINT IDM_OPEN = 1001, IDM_REFRESH = 1002, IDM_AUTOSTART = 1003, IDM_EXIT = 1004;
constexpr auto kMinRefreshSeconds = 15;

NOTIFYICONDATAW MakeNid(HWND hwnd) {
    NOTIFYICONDATAW nid{};
    nid.cbSize = sizeof(nid);
    nid.hWnd = hwnd;
    nid.uID = TrayId;
    return nid;
}

std::wstring Widen(const std::string& s) {
    if (s.empty()) return {};
    int n = MultiByteToWideChar(CP_UTF8, 0, s.data(), static_cast<int>(s.size()), nullptr, 0);
    std::wstring w(n, L'\0');
    MultiByteToWideChar(CP_UTF8, 0, s.data(), static_cast<int>(s.size()), w.data(), n);
    return w;
}

std::wstring Truncate(const std::wstring& s, size_t max) {
    return s.size() < max ? s : s.substr(0, max - 3) + L"...";
}

// Hidden devices in the tray menu: index i gets command IdHiddenBase + i
constexpr UINT IdHiddenBase = 3000;
std::vector<std::string> g_hiddenIds;

HMENU BuildHiddenMenu() {
    g_hiddenIds.clear();
    HMENU sub = CreatePopupMenu();
    for (const DeviceInfo* d : g_app->monitor.OrderedDevices()) {
        if (d->isTrayVisible) continue;
        UINT id = IdHiddenBase + static_cast<UINT>(g_hiddenIds.size());
        g_hiddenIds.push_back(d->id);

        // Submenu per device, with one action: show it on the tray again
        HMENU device = CreatePopupMenu();
        AppendMenuW(device, MF_STRING, id, L"Mostrar dispositivo");
        std::wstring name = Widen(d->name);
        AppendMenuW(sub, MF_POPUP, reinterpret_cast<UINT_PTR>(device), name.c_str());
    }
    if (g_hiddenIds.empty()) AppendMenuW(sub, MF_STRING | MF_GRAYED, 0, L"Nenhum dispositivo oculto");
    return sub;
}

LRESULT CALLBACK MessageWndProc(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam) {
    static UINT taskbarCreated = RegisterWindowMessageW(L"TaskbarCreated");

    if (msg == taskbarCreated) {
        // Explorer restarted: the tray icon is gone and must be added again
        g_app->UpdateTray();
        return 0;
    }

    switch (msg) {
        case WM_APP_POST: {
            auto* fn = reinterpret_cast<std::function<void()>*>(lParam);
            try {
                (*fn)();
            } catch (const std::exception& ex) {
                LogCrash("Post", ex.what());
            }
            delete fn;
            return 0;
        }

        case WM_APP_TRAY: {
            int event = static_cast<int>(LOWORD(lParam));
            switch (event) {
                case NIN_POPUPOPEN: Flyout_Show(); break;
                case NIN_POPUPCLOSE: Flyout_ScheduleHide(); break;
                case WM_LBUTTONUP:
                case WM_LBUTTONDBLCLK:
                case NIN_SELECT:
                case NIN_KEYSELECT: Flyout_Show(); break;
                case WM_RBUTTONUP:
                case WM_CONTEXTMENU: g_app->ShowContextMenu(); break;
                default: break;
            }
            return 0;
        }

        case WM_TIMER:
            switch (wParam) {
                case kTimerRefresh: g_app->RefreshAll(); break;
                case kTimerPromote1:
                case kTimerPromote2:
                case kTimerPromote3:
                    KillTimer(hwnd, wParam);
                    if (g_app->settings.Settings().promoteTrayIcons) PromoteOwnTrayIcons(ExecutablePath());
                    break;
                default: break;
            }
            return 0;

        case WM_COMMAND:
            switch (LOWORD(wParam)) {
                case IDM_OPEN: Flyout_Show(); break;
                case IDM_REFRESH: g_app->RefreshAll(); break;
                case IDM_AUTOSTART: {
                    bool enable = !IsAutostartEnabled();
                    SetAutostart(enable, ExecutablePath());
                    g_app->settings.Mutable().startWithWindows = enable;
                    g_app->settings.Save();
                    break;
                }
                case IDM_EXIT: DestroyWindow(hwnd); break;
                default: {
                    UINT id = LOWORD(wParam);
                    if (id >= IdHiddenBase && id - IdHiddenBase < g_hiddenIds.size()) {
                        std::string devId = g_hiddenIds[id - IdHiddenBase];  // copy: the change may refresh the list
                        g_app->monitor.SetTrayVisibility(devId, true);
                    }
                    break;
                }
            }
            return 0;

        case WM_DESTROY:
            PostQuitMessage(0);
            return 0;

        default:
            return DefWindowProcW(hwnd, msg, wParam, lParam);
    }
}

}  // namespace

AppState::AppState(HINSTANCE inst)
    : instance(inst),
      settings(SettingsStore::DefaultPath()),
      notifications(settings.Settings(), [this](const NotificationPayload& p) { ShowBalloon(p); }),
      monitor(settings, notifications),
      bluetooth([this](std::function<void()> fn) { Post(std::move(fn)); }) {}

AppState::~AppState() {
    if (trayIcon) DestroyIcon(trayIcon);
}

void AppState::Post(std::function<void()> fn) {
    if (!hwnd) return;
    auto* heap = new std::function<void()>(std::move(fn));
    if (!PostMessageW(hwnd, WM_APP_POST, 0, reinterpret_cast<LPARAM>(heap))) delete heap;
}

void AppState::RefreshAll() {
    if (refreshing) return;
    refreshing = true;

    std::vector<std::string> ids = monitor.Ids();
    std::thread([this, ids = std::move(ids)]() {
        // Receivers: discover new slots first, then query every known id
        std::vector<std::string> all = ids;
        for (const auto& slot : logitech.Discover()) {
            all.push_back(slot.id);
            Post([this, slot]() {
                if (monitor.Find(slot.id)) return;
                DeviceInfo d;
                d.id = slot.id;
                d.name = slot.name;
                d.type = ClassifyDeviceType(slot.name);
                d.isConnected = true;
                monitor.OnDiscovered(std::move(d));
            });
        }

        std::vector<std::thread> workers;
        for (const auto& id : all) workers.emplace_back([this, id]() { QueryDevice(id); });
        for (auto& w : workers) w.join();

        Post([this]() { refreshing = false; });
    }).detach();
}

void AppState::QueryDevice(const std::string& id) {
    if (LogitechScanner::IsLogitechId(id)) {
        auto level = logitech.ReadBattery(id);
        auto now = Clock::now();
        Post([this, id, level, now]() { monitor.ApplyLogitechResult(id, level, now); });
        return;
    }
    auto reading = bluetooth.ReadBattery(id, std::chrono::seconds(3));
    Post([this, id, reading]() { monitor.ApplyQueryResult(id, reading); });
}

void AppState::UpdateTray() {
    if (!hwnd) return;
    auto devices = monitor.DevicesForTray();
    if (devices.size() > static_cast<size_t>(std::max(1, settings.Settings().maxTrayIcons))) {
        devices.resize(static_cast<size_t>(std::max(1, settings.Settings().maxTrayIcons)));
    }

    HICON icon = CreateTrayIcon(devices);
    NOTIFYICONDATAW nid = MakeNid(hwnd);
    nid.uFlags = NIF_MESSAGE | NIF_ICON;
    nid.uCallbackMessage = WM_APP_TRAY;
    nid.hIcon = icon;

    static bool added = false;
    if (!added) {
        Shell_NotifyIconW(NIM_ADD, &nid);
        nid.uVersion = NOTIFYICON_VERSION_4;
        Shell_NotifyIconW(NIM_SETVERSION, &nid);
        added = true;
        if (settings.Settings().promoteTrayIcons) {
            SetTimer(hwnd, kTimerPromote1, 500, nullptr);
            SetTimer(hwnd, kTimerPromote2, 2000, nullptr);
            SetTimer(hwnd, kTimerPromote3, 5000, nullptr);
        }
    } else {
        Shell_NotifyIconW(NIM_MODIFY, &nid);
    }

    if (trayIcon) DestroyIcon(trayIcon);
    trayIcon = icon;
}

void AppState::ShowBalloon(const NotificationPayload& payload) {
    if (!hwnd) return;
    NOTIFYICONDATAW nid = MakeNid(hwnd);
    nid.uFlags = NIF_INFO;
    std::wstring title = Truncate(Widen(payload.title), 63);
    std::wstring message = Truncate(Widen(payload.message), 255);
    wcsncpy_s(nid.szInfoTitle, title.c_str(), _TRUNCATE);
    wcsncpy_s(nid.szInfo, message.c_str(), _TRUNCATE);
    nid.dwInfoFlags = payload.isWarning ? NIIF_WARNING : NIIF_INFO;
    Shell_NotifyIconW(NIM_MODIFY, &nid);
}

void AppState::ShowContextMenu() {
    HMENU menu = CreatePopupMenu();
    AppendMenuW(menu, MF_STRING, IDM_OPEN, L"Mostrar dispositivos");
    AppendMenuW(menu, MF_STRING, IDM_REFRESH, L"Atualizar Todos os Dispositivos");
    AppendMenuW(menu, MF_STRING | (IsAutostartEnabled() ? MF_CHECKED : 0), IDM_AUTOSTART, L"Iniciar com o Windows");
    AppendMenuW(menu, MF_SEPARATOR, 0, nullptr);
    AppendMenuW(menu, MF_POPUP, reinterpret_cast<UINT_PTR>(BuildHiddenMenu()), L"Dispositivos ocultos");
    AppendMenuW(menu, MF_SEPARATOR, 0, nullptr);
    AppendMenuW(menu, MF_STRING, IDM_EXIT, L"Sair do Batto");

    POINT pt;
    GetCursorPos(&pt);
    SetForegroundWindow(hwnd);  // required so the menu closes when the user clicks elsewhere
    TrackPopupMenu(menu, TPM_RIGHTBUTTON, pt.x, pt.y, 0, hwnd, nullptr);
    PostMessageW(hwnd, WM_NULL, 0, 0);
    DestroyMenu(menu);
}

void AppState::ApplyRefreshInterval() {
    if (!hwnd) return;
    int seconds = std::max(kMinRefreshSeconds, settings.Settings().refreshIntervalSeconds);
    SetTimer(hwnd, kTimerRefresh, static_cast<UINT>(seconds) * 1000u, nullptr);
}

void AppState::OnDevicesChanged() {
    UpdateTray();
    Flyout_Invalidate();
}

}  // namespace batto::win

using namespace batto;
using namespace batto::win;

int WINAPI wWinMain(HINSTANCE instance, HINSTANCE, LPWSTR, int) {
    SetProcessDpiAwarenessContext(DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE_V2);

    HANDLE mutex = CreateMutexW(nullptr, TRUE, kMutexName);
    if (GetLastError() == ERROR_ALREADY_EXISTS) {
        MessageBoxW(nullptr, L"O Batto já está em execução na barra de tarefas.", L"Batto", MB_OK | MB_ICONINFORMATION);
        return 0;
    }

    INITCOMMONCONTROLSEX icc{sizeof(icc), ICC_LISTVIEW_CLASSES};
    InitCommonControlsEx(&icc);

    WNDCLASSEXW wc{};
    wc.cbSize = sizeof(wc);
    wc.lpfnWndProc = MessageWndProc;
    wc.hInstance = instance;
    wc.lpszClassName = kMsgClass;
    RegisterClassExW(&wc);
    Flyout_Register(instance);

    // Never freed on purpose: detached refresh threads still use it when the window loop ends
    AppState& app = *new AppState(instance);
    g_app = &app;

    app.hwnd = CreateWindowExW(0, kMsgClass, L"Batto", 0, 0, 0, 0, 0, HWND_MESSAGE, nullptr, instance, nullptr);
    if (!app.hwnd) return 1;

    // Bluetooth events arrive on the UI thread through Post
    app.bluetooth.OnDiscovered([&app](DeviceInfo d) {
        std::string id = d.id;
        app.monitor.OnDiscovered(std::move(d));
        std::thread([&app, id]() { app.QueryDevice(id); }).detach();
    });
    app.bluetooth.OnUpdated([&app](const std::string& id, std::optional<bool> connected, std::optional<BatteryReading> reading) {
        app.monitor.OnUpdated(id, connected, reading);
    });
    app.bluetooth.OnRemoved([&app](const std::string& id) {
        app.monitor.OnRemoved(id);
        app.bluetooth.Forget(id);
    });
    app.bluetooth.OnGattPushed([&app](const std::string& id, int level) {
        app.monitor.OnUpdated(id, std::nullopt, BatteryReading{level, "GATT (0x180F)"});
    });
    app.monitor.SetChangedCallback([&app]() { app.OnDevicesChanged(); });

    app.ApplyRefreshInterval();
    app.bluetooth.Start();
    app.UpdateTray();
    app.RefreshAll();

    MSG msg;
    while (GetMessageW(&msg, nullptr, 0, 0) > 0) {
        TranslateMessage(&msg);
        DispatchMessageW(&msg);
    }

    NOTIFYICONDATAW nid = MakeNid(app.hwnd);
    Shell_NotifyIconW(NIM_DELETE, &nid);
    app.bluetooth.Stop();
    app.hwnd = nullptr;
    g_app = nullptr;
    ReleaseMutex(mutex);
    CloseHandle(mutex);
    return 0;
}
