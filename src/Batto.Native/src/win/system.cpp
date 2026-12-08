#include "batto/win/system.h"

#include <windows.h>

#include <chrono>
#include <cstdlib>
#include <ctime>
#include <filesystem>
#include <fstream>

namespace batto::win {
namespace {

constexpr wchar_t kRunKey[] = L"Software\\Microsoft\\Windows\\CurrentVersion\\Run";
constexpr wchar_t kRunValue[] = L"BattoBluetoothBatteryTray";
constexpr wchar_t kNotifyIconSettingsKey[] = L"Control Panel\\NotifyIconSettings";

}  // namespace

std::wstring ExecutablePath() {
    wchar_t buf[MAX_PATH * 4];
    DWORD n = GetModuleFileNameW(nullptr, buf, static_cast<DWORD>(std::size(buf)));
    return std::wstring(buf, n);
}

bool IsAutostartEnabled() {
    HKEY key;
    if (RegOpenKeyExW(HKEY_CURRENT_USER, kRunKey, 0, KEY_QUERY_VALUE, &key) != ERROR_SUCCESS) return false;
    bool found = RegQueryValueExW(key, kRunValue, nullptr, nullptr, nullptr, nullptr) == ERROR_SUCCESS;
    RegCloseKey(key);
    return found;
}

void SetAutostart(bool enabled, const std::wstring& exePath) {
    HKEY key;
    if (RegOpenKeyExW(HKEY_CURRENT_USER, kRunKey, 0, KEY_SET_VALUE, &key) != ERROR_SUCCESS) return;
    if (enabled) {
        std::wstring command = L"\"" + exePath + L"\" --minimized";
        RegSetValueExW(key, kRunValue, 0, REG_SZ, reinterpret_cast<const BYTE*>(command.c_str()),
                       static_cast<DWORD>((command.size() + 1) * sizeof(wchar_t)));
    } else {
        RegDeleteValueW(key, kRunValue);
    }
    RegCloseKey(key);
}

int PromoteOwnTrayIcons(const std::wstring& exePath) {
    HKEY root;
    if (RegOpenKeyExW(HKEY_CURRENT_USER, kNotifyIconSettingsKey, 0, KEY_READ | KEY_SET_VALUE, &root) != ERROR_SUCCESS) return 0;

    int promoted = 0;
    wchar_t name[256];
    for (DWORD i = 0;; ++i) {
        DWORD nameLen = static_cast<DWORD>(std::size(name));
        if (RegEnumKeyExW(root, i, name, &nameLen, nullptr, nullptr, nullptr, nullptr) != ERROR_SUCCESS) break;

        HKEY entry;
        if (RegOpenKeyExW(root, name, 0, KEY_READ | KEY_SET_VALUE, &entry) != ERROR_SUCCESS) continue;

        wchar_t path[MAX_PATH * 4];
        DWORD pathBytes = sizeof(path);
        bool matches = RegQueryValueExW(entry, L"ExecutablePath", nullptr, nullptr,
                                        reinterpret_cast<BYTE*>(path), &pathBytes) == ERROR_SUCCESS &&
                       _wcsicmp(path, exePath.c_str()) == 0;
        if (matches) {
            DWORD promotedValue = 0, size = sizeof(promotedValue), type = 0;
            bool already = RegQueryValueExW(entry, L"IsPromoted", nullptr, &type,
                                            reinterpret_cast<BYTE*>(&promotedValue), &size) == ERROR_SUCCESS &&
                           type == REG_DWORD && promotedValue == 1;
            if (!already) {
                DWORD one = 1;
                RegSetValueExW(entry, L"IsPromoted", 0, REG_DWORD, reinterpret_cast<const BYTE*>(&one), sizeof(one));
            }
            ++promoted;
        }
        RegCloseKey(entry);
    }
    RegCloseKey(root);
    return promoted;
}

bool WindowsUsesLightTheme() {
    HKEY key;
    if (RegOpenKeyExW(HKEY_CURRENT_USER, L"Software\\Microsoft\\Windows\\CurrentVersion\\Themes\\Personalize", 0,
                      KEY_READ, &key) != ERROR_SUCCESS) {
        return false;
    }
    DWORD value = 0, size = sizeof(value);
    bool light = RegQueryValueExW(key, L"AppsUseLightTheme", nullptr, nullptr, reinterpret_cast<BYTE*>(&value), &size) ==
                     ERROR_SUCCESS && value != 0;
    RegCloseKey(key);
    return light;
}

void LogCrash(const std::string& context, const std::string& detail) {
    try {
        namespace fs = std::filesystem;
        char* appData = nullptr;
        size_t len = 0;
        fs::path base = (_dupenv_s(&appData, &len, "APPDATA") == 0 && appData) ? fs::path(appData) : fs::path(".");
        std::free(appData);

        fs::path dir = base / "Batto";
        std::error_code ec;
        fs::create_directories(dir, ec);

        std::time_t now = std::time(nullptr);
        std::tm tm{};
        localtime_s(&tm, &now);
        char stamp[32];
        std::strftime(stamp, sizeof stamp, "%Y-%m-%d %H:%M:%S", &tm);

        // Keep one previous log, so crash.log cannot grow without limit
        constexpr std::uintmax_t kMaxLogBytes = 256 * 1024;
        fs::path log = dir / "crash.log";
        std::error_code sizeEc;
        const auto size = fs::file_size(log, sizeEc);
        if (!sizeEc && size > kMaxLogBytes) fs::rename(log, dir / "crash.log.old", ec);

        std::ofstream out(log, std::ios::app);
        out << "[" << stamp << "] " << context << "\n" << detail << "\n" << std::string(50, '-') << "\n";
    } catch (...) {
    }
}

}  // namespace batto::win
