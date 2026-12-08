// Device manager window: one row per paired device. Double-click toggles "Na barra";
// right-click opens the menu with tray visibility, icon type and priority.
// Created when opened and destroyed when closed, so it costs nothing while the app sits in the tray.
#include <windows.h>
#include <commctrl.h>

#include <string>
#include <vector>

#include "app_internal.h"
#include "batto/battery.h"

namespace batto::win {
namespace {

constexpr wchar_t kMainClass[] = L"BattoMainWindow";
constexpr int kListId = 100;
constexpr UINT IdToggleTray = 2001;
constexpr UINT IdTypeBase = 2100;   // 2100 + DeviceType
constexpr UINT IdPriorityUp = 2201;
constexpr UINT IdPriorityDown = 2202;
constexpr DeviceType kTypes[] = {DeviceType::Generic, DeviceType::Headphones, DeviceType::Headset,
                                 DeviceType::Speaker, DeviceType::Mouse, DeviceType::Keyboard,
                                 DeviceType::Gamepad, DeviceType::Phone, DeviceType::Pen};

HWND g_main = nullptr;
HWND g_list = nullptr;
std::vector<std::string> g_rowIds;  // list row -> device id
std::string g_menuId;               // device the open context menu belongs to

std::wstring Wide(const std::string& s) {
    if (s.empty()) return {};
    int n = MultiByteToWideChar(CP_UTF8, 0, s.data(), static_cast<int>(s.size()), nullptr, 0);
    std::wstring w(n, L'\0');
    MultiByteToWideChar(CP_UTF8, 0, s.data(), static_cast<int>(s.size()), w.data(), n);
    return w;
}

void AddColumn(int index, const wchar_t* title, int width) {
    LVCOLUMNW col{};
    col.mask = LVCF_TEXT | LVCF_WIDTH;
    col.cx = width;
    col.pszText = const_cast<wchar_t*>(title);
    ListView_InsertColumn(g_list, index, &col);
}

void Fill() {
    if (!g_list) return;
    ListView_DeleteAllItems(g_list);
    g_rowIds.clear();

    int row = 0;
    for (const DeviceInfo* d : g_app->monitor.OrderedDevices()) {
        g_rowIds.push_back(d->id);

        std::wstring name = Wide(d->name);
        LVITEMW item{};
        item.mask = LVIF_TEXT;
        item.iItem = row;
        item.pszText = name.data();
        ListView_InsertItem(g_list, &item);

        std::wstring status = d->isConnected ? L"Conectado" : L"Desconectado";
        std::wstring battery = d->batteryLevel ? std::to_wstring(*d->batteryLevel) + L"%"
                                               : (d->hasBatteryInfo ? L"Lendo..." : L"N/D");
        std::wstring source = Wide(d->batterySource);
        std::wstring tray = d->isTrayVisible ? L"Sim" : L"Não";

        const std::wstring* columns[] = {&status, &battery, &source, &tray};
        for (int c = 0; c < 4; ++c) {
            ListView_SetItemText(g_list, row, c + 1, const_cast<wchar_t*>(columns[c]->c_str()));
        }
        ++row;
    }
}

void ShowDeviceMenu(HWND hwnd, int row) {
    if (row < 0 || row >= static_cast<int>(g_rowIds.size())) return;
    g_menuId = g_rowIds[row];
    const DeviceInfo* d = g_app->monitor.Find(g_menuId);
    if (!d) return;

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

LRESULT CALLBACK MainWndProc(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam) {
    switch (msg) {
        case WM_CREATE: {
            RECT client;
            GetClientRect(hwnd, &client);
            HFONT gui = static_cast<HFONT>(GetStockObject(DEFAULT_GUI_FONT));

            g_list = CreateWindowExW(WS_EX_CLIENTEDGE, WC_LISTVIEWW, L"",
                                     WS_CHILD | WS_VISIBLE | LVS_REPORT | LVS_SINGLESEL | LVS_SHOWSELALWAYS,
                                     0, 0, client.right, client.bottom, hwnd,
                                     reinterpret_cast<HMENU>(static_cast<INT_PTR>(kListId)), GetModuleHandleW(nullptr), nullptr);
            SendMessageW(g_list, WM_SETFONT, reinterpret_cast<WPARAM>(gui), TRUE);
            ListView_SetExtendedListViewStyle(g_list, LVS_EX_FULLROWSELECT | LVS_EX_DOUBLEBUFFER);
            AddColumn(0, L"Dispositivo", 240);
            AddColumn(1, L"Status", 110);
            AddColumn(2, L"Bateria", 80);
            AddColumn(3, L"Origem", 180);
            AddColumn(4, L"Na barra", 80);
            Fill();
            return 0;
        }
        case WM_SIZE:
            if (g_list) MoveWindow(g_list, 0, 0, LOWORD(lParam), HIWORD(lParam), TRUE);
            return 0;
        case WM_COMMAND: {
            UINT id = LOWORD(wParam);
            HandleDeviceCommand(id);
            return 0;
        }
        case WM_NOTIFY: {
            auto* hdr = reinterpret_cast<NMHDR*>(lParam);
            if (hdr->idFrom != kListId) return 0;
            auto* act = reinterpret_cast<NMITEMACTIVATE*>(lParam);
            if (hdr->code == NM_DBLCLK && act->iItem >= 0 && act->iItem < static_cast<int>(g_rowIds.size())) {
                const std::string& id = g_rowIds[act->iItem];
                const DeviceInfo* d = g_app->monitor.Find(id);
                if (d) g_app->monitor.SetTrayVisibility(id, !d->isTrayVisible);
            } else if (hdr->code == NM_RCLICK) {
                ShowDeviceMenu(hwnd, act->iItem);
            }
            return 0;
        }
        case WM_DESTROY:
            // Freeing the window here returns its memory; the monitor keeps running in the tray
            g_list = nullptr;
            g_main = nullptr;
            return 0;
        default:
            return DefWindowProcW(hwnd, msg, wParam, lParam);
    }
}

}  // namespace

void MainWindow_Show(HINSTANCE instance) {
    if (!g_main) {
        WNDCLASSEXW wc{};
        wc.cbSize = sizeof(wc);
        wc.lpfnWndProc = MainWndProc;
        wc.hInstance = instance;
        wc.hCursor = LoadCursorW(nullptr, IDC_ARROW);
        wc.hbrBackground = reinterpret_cast<HBRUSH>(COLOR_WINDOW + 1);
        wc.lpszClassName = kMainClass;
        RegisterClassExW(&wc);  // harmless if already registered

        g_main = CreateWindowExW(0, kMainClass, L"Batto - Gerenciador de Bateria", WS_OVERLAPPEDWINDOW,
                                 CW_USEDEFAULT, CW_USEDEFAULT, 720, 420, nullptr, nullptr, instance, nullptr);
        if (!g_main) return;
    }
    ShowWindow(g_main, SW_SHOW);
    SetForegroundWindow(g_main);
}

void MainWindow_Refresh() {
    if (g_main) Fill();
}

}  // namespace batto::win
