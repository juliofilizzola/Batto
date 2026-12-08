#pragma once
// Internal wiring of the Win32 app. Not part of the public headers.
#include <windows.h>

#include <functional>
#include <string>
#include <vector>

#include "batto/monitor.h"
#include "batto/notifications.h"
#include "batto/settings.h"
#include "batto/win/bluetooth_source.h"
#include "batto/win/logitech_scanner.h"

namespace batto::win {

inline constexpr UINT WM_APP_POST = WM_APP + 1;     // lParam: heap-allocated std::function<void()>
inline constexpr UINT WM_APP_TRAY = WM_APP + 100;   // tray icon callback
inline constexpr UINT_PTR kTimerRefresh = 1;
inline constexpr UINT_PTR kTimerPromote1 = 2;
inline constexpr UINT_PTR kTimerPromote2 = 3;
inline constexpr UINT_PTR kTimerPromote3 = 4;
inline constexpr UINT_PTR kTimerFlyoutHide = 5;
inline constexpr UINT TrayId = 1001;

struct AppState {
    explicit AppState(HINSTANCE instance);
    ~AppState();

    HINSTANCE instance;
    HWND hwnd = nullptr;  // hidden message window
    SettingsStore settings;
    NotificationManager notifications;
    DeviceMonitor monitor;
    BluetoothSource bluetooth;
    LogitechScanner logitech;

    HICON trayIcon = nullptr;
    bool refreshing = false;

    void Post(std::function<void()> fn);
    void RefreshAll();
    void QueryDevice(const std::string& id);
    void UpdateTray();
    void ShowBalloon(const NotificationPayload& payload);
    void ShowContextMenu();
    void ApplyRefreshInterval();
    void OnDevicesChanged();
};

extern AppState* g_app;

// Flyout (hover card) window
void Flyout_Register(HINSTANCE instance);
void Flyout_Show();
void Flyout_ScheduleHide();
void Flyout_Invalidate();

// Main window (device list)
void MainWindow_Show(HINSTANCE instance);
void MainWindow_Refresh();

// Settings window (singleton)

// Shared colours for the current theme
struct Palette {
    COLORREF surface, border, text, muted, accent;
};
Palette CurrentPalette();

}  // namespace batto::win
