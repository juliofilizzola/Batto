// Device card over the tray icon: one row per device. Never takes focus.
// Double-click a row toggles "Mostrar na barra"; right-click opens the menu with icon type and priority.
#include <windows.h>
#include <windowsx.h>
#include <dwmapi.h>

#include <algorithm>
#include <string>
#include <string_view>
#include <vector>

#include "app_internal.h"
#include "batto/battery.h"
#include "batto/win/ring.h"
#include "batto/win/system.h"

namespace batto::win {
namespace {

constexpr wchar_t kFlyoutClass[] = L"BattoFlyout";
constexpr int kWidth = 240;
constexpr int kRowHeight = 42;
constexpr int kPad = 6;
constexpr int kEmptyHeight = 34;
constexpr UINT_PTR kHideDelayMs = 400;
constexpr BYTE kOpacity = 236;  // 0-255; about 92% opaque
constexpr UINT IdToggleTray = 2001;
constexpr UINT IdTypeBase = 2100;   // 2100 + DeviceType
constexpr UINT IdPriorityUp = 2201;
constexpr UINT IdPriorityDown = 2202;
constexpr DeviceType kTypes[] = {DeviceType::Generic, DeviceType::Headphones, DeviceType::Headset,
                                 DeviceType::Speaker, DeviceType::Mouse, DeviceType::Keyboard,
                                 DeviceType::Gamepad, DeviceType::Phone, DeviceType::Pen};

HWND g_flyout = nullptr;
bool g_tracking = false;
std::string g_menuId;  // device the open context menu belongs to

COLORREF Rgb(std::string_view hex) {
    auto nib = [](char c) -> int {
        if (c >= '0' && c <= '9') return c - '0';
        if (c >= 'a' && c <= 'f') return c - 'a' + 10;
        if (c >= 'A' && c <= 'F') return c - 'A' + 10;
        return 0;
    };
    int r = nib(hex[1]) * 16 + nib(hex[2]);
    int g = nib(hex[3]) * 16 + nib(hex[4]);
    int b = nib(hex[5]) * 16 + nib(hex[6]);
    return RGB(r, g, b);
}

std::wstring Wide(const std::string& s) {
    if (s.empty()) return {};
    int n = MultiByteToWideChar(CP_UTF8, 0, s.data(), static_cast<int>(s.size()), nullptr, 0);
    std::wstring w(n, L'\0');
    MultiByteToWideChar(CP_UTF8, 0, s.data(), static_cast<int>(s.size()), w.data(), n);
    return w;
}

// Only devices shown on the tray; hidden ones are listed in the tray menu
std::vector<const DeviceInfo*> VisibleDevices() {
    std::vector<const DeviceInfo*> list;
    for (const DeviceInfo* d : g_app->monitor.OrderedDevices()) {
        if (d->isTrayVisible) list.push_back(d);
    }
    return list;
}

// Row order is the same as Paint: VisibleDevices() returns the same list each time
const DeviceInfo* DeviceAt(int row) {
    auto list = VisibleDevices();
    return row >= 0 && row < static_cast<int>(list.size()) ? list[row] : nullptr;
}

int RowAt(LPARAM lParam) {
    int y = GET_Y_LPARAM(lParam) - kPad;
    return y < 0 ? -1 : y / kRowHeight;
}

int DesiredHeight() {
    int rows = static_cast<int>(VisibleDevices().size());
    int height = rows == 0 ? kEmptyHeight + 2 * kPad : rows * kRowHeight + 2 * kPad;
    RECT work;
    SystemParametersInfoW(SPI_GETWORKAREA, 0, &work, 0);
    return std::min(height, static_cast<int>(work.bottom - work.top) - 8);  // rows past this are cut off
}

void Paint(HWND hwnd, HDC hdc) {
    RECT client;
    GetClientRect(hwnd, &client);
    Palette p = CurrentPalette();

    HBRUSH bg = CreateSolidBrush(p.surface);
    HPEN border = CreatePen(PS_SOLID, 1, p.border);
    HGDIOBJ oldBrush = SelectObject(hdc, bg);
    HGDIOBJ oldPen = SelectObject(hdc, border);
    RoundRect(hdc, client.left, client.top, client.right, client.bottom, 10, 10);
    SelectObject(hdc, oldBrush);
    SelectObject(hdc, oldPen);
    DeleteObject(bg);
    DeleteObject(border);

    SetBkMode(hdc, TRANSPARENT);
    HFONT fontName = CreateFontW(-13, 0, 0, 0, FW_SEMIBOLD, FALSE, FALSE, FALSE, DEFAULT_CHARSET, OUT_DEFAULT_PRECIS,
                             CLIP_DEFAULT_PRECIS, CLEARTYPE_QUALITY, DEFAULT_PITCH, L"Segoe UI");
    HFONT fontSmall = CreateFontW(-11, 0, 0, 0, FW_NORMAL, FALSE, FALSE, FALSE, DEFAULT_CHARSET, OUT_DEFAULT_PRECIS,
                              CLIP_DEFAULT_PRECIS, CLEARTYPE_QUALITY, DEFAULT_PITCH, L"Segoe UI");
    HFONT fontBig = CreateFontW(-16, 0, 0, 0, FW_BOLD, FALSE, FALSE, FALSE, DEFAULT_CHARSET, OUT_DEFAULT_PRECIS,
                            CLIP_DEFAULT_PRECIS, CLEARTYPE_QUALITY, DEFAULT_PITCH, L"Segoe UI");
    HGDIOBJ oldFont = SelectObject(hdc, fontName);

    auto devices = VisibleDevices();
    if (devices.empty()) {
        SetTextColor(hdc, p.muted);
        RECT r{client.left + kPad + 6, client.top + kPad, client.right - kPad, client.bottom - kPad};
        SelectObject(hdc, fontSmall);
        DrawTextW(hdc, L"Nenhum dispositivo encontrado", -1, &r, DT_LEFT | DT_VCENTER | DT_SINGLELINE);
    }

    int y = client.top + kPad;
    for (const DeviceInfo* d : devices) {
        DrawSummaryRing(hdc, client.left + kPad + 2, y + 9, 24, {d});

        // Name (with type glyph) on the first line, status below
        std::string label = std::string(TypeGlyph(d->type)) + " " + d->name;
        std::wstring wlabel = Wide(label);

        SetTextColor(hdc, p.text);
        SelectObject(hdc, fontName);
        RECT nameRect{client.left + kPad + 34, y + 6, client.right - 52, y + 22};
        DrawTextW(hdc, wlabel.c_str(), -1, &nameRect, DT_LEFT | DT_SINGLELINE | DT_END_ELLIPSIS);

        SetTextColor(hdc, p.muted);
        SelectObject(hdc, fontSmall);
        std::wstring status = d->isConnected ? L"Conectado" : L"Desconectado";
        if (d->isTrayVisible) status += L" · na barra";
        RECT statusRect{client.left + kPad + 34, y + 22, client.right - 52, y + 36};
        DrawTextW(hdc, status.c_str(), -1, &statusRect, DT_LEFT | DT_SINGLELINE);

        std::wstring battery = d->batteryLevel ? std::to_wstring(*d->batteryLevel) + L"%"
                                               : (d->hasBatteryInfo ? L"Lendo..." : L"N/D");
        SetTextColor(hdc, Rgb(GetHexColor(GetFaixa(d->batteryLevel))));
        SelectObject(hdc, fontBig);
        RECT batteryRect{client.right - 56, y + 9, client.right - kPad - 2, y + 33};
        DrawTextW(hdc, battery.c_str(), -1, &batteryRect, DT_RIGHT | DT_VCENTER | DT_SINGLELINE);

        y += kRowHeight;
    }

    SelectObject(hdc, oldFont);
    DeleteObject(fontName);
    DeleteObject(fontSmall);
    DeleteObject(fontBig);
}

void ShowDeviceMenu(HWND hwnd, const DeviceInfo* d) {
    if (!d) return;
    g_menuId = d->id;

    HMENU typeMenu = CreatePopupMenu();
    for (DeviceType t : kTypes) {
        std::wstring label = Wide(std::string(TypeLabel(t)));
        AppendMenuW(typeMenu, MF_STRING | (d->type == t ? MF_CHECKED : 0), IdTypeBase + static_cast<UINT>(t), label.c_str());
    }

    HMENU menu = CreatePopupMenu();
    AppendMenuW(menu, MF_STRING | (d->isTrayVisible ? MF_CHECKED : 0), IdToggleTray, L"Mostrar na barra");
    AppendMenuW(menu, MF_POPUP, reinterpret_cast<UINT_PTR>(typeMenu), L"Tipo do ícone");
    AppendMenuW(menu, MF_SEPARATOR, 0, nullptr);
    AppendMenuW(menu, MF_STRING, IdPriorityUp, L"Aumentar prioridade");
    AppendMenuW(menu, MF_STRING, IdPriorityDown, L"Diminuir prioridade");

    POINT pt;
    GetCursorPos(&pt);
    SetForegroundWindow(hwnd);
    TrackPopupMenu(menu, TPM_RIGHTBUTTON, pt.x, pt.y, 0, hwnd, nullptr);
    PostMessageW(hwnd, WM_NULL, 0, 0);
    DestroyMenu(menu);  // also destroys typeMenu, which it owns
}

void HandleDeviceCommand(UINT id) {
    const DeviceInfo* d = g_app->monitor.Find(g_menuId);
    if (!d) return;

    if (id == IdToggleTray) {
        g_app->monitor.SetTrayVisibility(g_menuId, !d->isTrayVisible);
    } else if (id >= IdTypeBase && id < IdTypeBase + 16) {
        g_app->monitor.SetType(g_menuId, static_cast<DeviceType>(id - IdTypeBase));
    } else if (id == IdPriorityUp) {
        g_app->monitor.SetPriority(g_menuId, d->priority + 1);
    } else if (id == IdPriorityDown) {
        g_app->monitor.SetPriority(g_menuId, d->priority - 1);
    }
}

LRESULT CALLBACK FlyoutWndProc(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam) {
    switch (msg) {
        case WM_PAINT: {
            PAINTSTRUCT ps;
            HDC hdc = BeginPaint(hwnd, &ps);
            Paint(hwnd, hdc);
            EndPaint(hwnd, &ps);
            return 0;
        }
        case WM_ERASEBKGND:
            return 1;  // Paint draws the whole background
        case WM_LBUTTONDBLCLK: {
            const DeviceInfo* d = DeviceAt(RowAt(lParam));
            if (d) {
                std::string id = d->id;  // copy: the toggle may refresh the list
                g_app->monitor.SetTrayVisibility(id, !d->isTrayVisible);
            }
            return 0;
        }
        case WM_RBUTTONUP:
            ShowDeviceMenu(hwnd, DeviceAt(RowAt(lParam)));
            return 0;
        case WM_COMMAND:
            HandleDeviceCommand(LOWORD(wParam));
            return 0;
        case WM_MOUSEMOVE: {
            if (!g_tracking) {
                TRACKMOUSEEVENT tme{sizeof(tme), TME_LEAVE, hwnd, 0};
                TrackMouseEvent(&tme);
                g_tracking = true;
            }
            KillTimer(hwnd, kTimerFlyoutHide);
            return 0;
        }
        case WM_MOUSELEAVE:
            g_tracking = false;
            Flyout_ScheduleHide();
            return 0;
        case WM_TIMER:
            if (wParam == kTimerFlyoutHide) {
                KillTimer(hwnd, kTimerFlyoutHide);
                ShowWindow(hwnd, SW_HIDE);
            }
            return 0;
        default:
            return DefWindowProcW(hwnd, msg, wParam, lParam);
    }
}

}  // namespace

Palette CurrentPalette() {
    const std::string& theme = g_app->settings.Settings().theme;
    bool light = theme == "Light" || (theme != "Dark" && WindowsUsesLightTheme());
    if (light) {
        return {Rgb("#FFFFFF"), Rgb("#E0E0E0"), Rgb("#1F1F1F"), Rgb("#6B7280"), Rgb("#1D4ED8")};
    }
    return {Rgb("#202020"), Rgb("#3A3A3A"), Rgb("#F3F3F3"), Rgb("#9CA3AF"), Rgb("#60A5FA")};
}

void Flyout_Register(HINSTANCE instance) {
    WNDCLASSEXW wc{};
    wc.cbSize = sizeof(wc);
    wc.style = CS_DBLCLKS;  // needed for WM_LBUTTONDBLCLK
    wc.lpfnWndProc = FlyoutWndProc;
    wc.hInstance = instance;
    wc.hCursor = LoadCursorW(nullptr, IDC_ARROW);
    wc.lpszClassName = kFlyoutClass;
    RegisterClassExW(&wc);
}

void Flyout_Show() {
    if (!g_flyout) {
        g_flyout = CreateWindowExW(WS_EX_TOOLWINDOW | WS_EX_TOPMOST | WS_EX_NOACTIVATE | WS_EX_LAYERED, kFlyoutClass,
                                   L"Batto", WS_POPUP, 0, 0, kWidth, DesiredHeight(), nullptr, nullptr,
                                   GetModuleHandleW(nullptr), nullptr);
        if (!g_flyout) return;
        SetLayeredWindowAttributes(g_flyout, 0, kOpacity, LWA_ALPHA);  // slight see-through; text stays readable
        // Windows 11 rounds the window corners itself; older systems ignore this and keep the RoundRect paint
        DWM_WINDOW_CORNER_PREFERENCE corners = DWMWCP_ROUND;
        DwmSetWindowAttribute(g_flyout, DWMWA_WINDOW_CORNER_PREFERENCE, &corners, sizeof(corners));
    }

    KillTimer(g_flyout, kTimerFlyoutHide);
    int height = DesiredHeight();
    POINT cursor;
    GetCursorPos(&cursor);

    RECT work;
    SystemParametersInfoW(SPI_GETWORKAREA, 0, &work, 0);
    int cx = static_cast<int>(cursor.x), cy = static_cast<int>(cursor.y);
    int left = std::clamp(cx - kWidth / 2, static_cast<int>(work.left) + 4, static_cast<int>(work.right) - kWidth - 4);
    int top = std::clamp(cy - height - 12, static_cast<int>(work.top) + 4, static_cast<int>(work.bottom) - height - 4);

    SetWindowPos(g_flyout, HWND_TOPMOST, left, top, kWidth, height, SWP_NOACTIVATE | SWP_SHOWWINDOW);
    InvalidateRect(g_flyout, nullptr, TRUE);
}

void Flyout_ScheduleHide() {
    if (g_flyout) SetTimer(g_flyout, kTimerFlyoutHide, kHideDelayMs, nullptr);
}

void Flyout_Invalidate() {
    if (!g_flyout || !IsWindowVisible(g_flyout)) return;
    SetWindowPos(g_flyout, nullptr, 0, 0, kWidth, DesiredHeight(), SWP_NOMOVE | SWP_NOACTIVATE | SWP_NOZORDER);
    InvalidateRect(g_flyout, nullptr, TRUE);
}

}  // namespace batto::win
