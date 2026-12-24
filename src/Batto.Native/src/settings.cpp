#include "batto/settings.h"

#include <cctype>
#include <climits>
#include <cmath>
#include <cstdlib>
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <sstream>
#ifndef _WIN32
#include <fcntl.h>
#include <unistd.h>
#endif

#include "batto/json.h"

namespace batto {
namespace fs = std::filesystem;
namespace {

// Converts a JSON number to int without undefined behavior: out-of-range and NaN values are clamped or zeroed.
int ToInt(double n) {
    if (std::isnan(n)) return 0;
    if (n <= static_cast<double>(INT_MIN)) return INT_MIN;
    if (n >= static_cast<double>(INT_MAX)) return INT_MAX;
    return static_cast<int>(n);
}

// PascalCase keys, as earlier versions wrote them.
void Read(const json::Value& root, std::string_view key, bool& out) {
    if (auto* v = root.Find(key); v && v->IsBool()) out = std::get<bool>(v->data);
}
void Read(const json::Value& root, std::string_view key, int& out) {
    if (auto* v = root.Find(key); v && v->IsNumber()) out = ToInt(std::get<double>(v->data));
}
void Read(const json::Value& root, std::string_view key, std::string& out) {
    if (auto* v = root.Find(key); v && v->IsString()) out = std::get<std::string>(v->data);
}

DeviceType ToDeviceType(double n) {
    int i = ToInt(n);
    return (i >= 0 && i <= static_cast<int>(DeviceType::Pen)) ? static_cast<DeviceType>(i) : DeviceType::Generic;
}

// Forces the bytes of a file to disk, so a power cut after the rename cannot leave an empty file.
bool FlushToDisk(const fs::path& file) {
#ifdef _WIN32
    static_cast<void>(file);
    return true;  // not done on Windows: the temp file and the rename still guard against half-written files
#else
    const int fd = ::open(file.c_str(), O_RDONLY);
    if (fd < 0) return false;
    const bool synced = ::fsync(fd) == 0;
    ::close(fd);
    return synced;
#endif
}

json::Value Num(double d) { return json::Value{d}; }
json::Value Bool(bool b) { return json::Value{b}; }
json::Value Str(const std::string& s) { return json::Value{s}; }

}  // namespace

SettingsStore::SettingsStore(std::string filePath) : path_(std::move(filePath)) {
    Load();
}

std::string SettingsStore::PathFromEnv(std::string_view xdgConfigHome, std::string_view home) {
    std::string base;
    if (!xdgConfigHome.empty()) {
        base = std::string(xdgConfigHome);
    } else if (!home.empty()) {
        base = std::string(home) + "/.config";
    } else {
        base = ".";
    }
    return base + "/Batto/settings.json";
}

std::string SettingsStore::DefaultPath() {
#ifdef _WIN32
    char* appData = nullptr;
    size_t len = 0;
    fs::path base = (_dupenv_s(&appData, &len, "APPDATA") == 0 && appData) ? fs::path(appData) : fs::path(".");
    std::free(appData);
    return (base / "Batto" / "settings.json").string();
#else
    const char* xdg = std::getenv("XDG_CONFIG_HOME");
    const char* home = std::getenv("HOME");
    return PathFromEnv(xdg ? xdg : "", home ? home : "");
#endif
}

void SettingsStore::Load() {
    settings_ = AppSettings{};
    keepBrokenFile_ = false;
    std::ifstream in(path_, std::ios::binary);
    if (!in) return;
    std::stringstream buffer;
    buffer << in.rdbuf();

    auto root = json::Parse(buffer.str());
    if (!root || !root->IsObject()) {
        // Kept aside: the next Save writes defaults, which would otherwise overwrite the user's preferences.
        in.close();
        std::error_code ec;
        fs::rename(path_, path_ + ".bad", ec);
        keepBrokenFile_ = static_cast<bool>(ec);
        return;
    }

    AppSettings& s = settings_;
    Read(*root, "RefreshIntervalSeconds", s.refreshIntervalSeconds);
    Read(*root, "StartWithWindows", s.startWithWindows);
    Read(*root, "StartMinimized", s.startMinimized);
    Read(*root, "NotifyLowBattery", s.notifyLowBattery);
    Read(*root, "NotifyCriticalBattery", s.notifyCriticalBattery);
    Read(*root, "NotifyConnected", s.notifyConnected);
    Read(*root, "NotifyDisconnected", s.notifyDisconnected);
    Read(*root, "MaxTrayIcons", s.maxTrayIcons);
    Read(*root, "PromoteTrayIcons", s.promoteTrayIcons);
    Read(*root, "Theme", s.theme);
    Read(*root, "UseWindowsTransparency", s.useWindowsTransparency);
    Read(*root, "SurfaceTransparency", s.surfaceTransparency);

    if (auto* anchors = root->Find("TrayAnchors"); anchors && anchors->IsObject()) {
        for (const auto& [layout, value] : std::get<json::Object>(anchors->data)) {
            const json::Value* x = value.Find("X");
            const json::Value* y = value.Find("Y");
            if (!x || !y || !x->IsNumber() || !y->IsNumber()) continue;
            s.trayAnchors[layout] = TrayAnchor{ToInt(std::get<double>(x->data)), ToInt(std::get<double>(y->data))};
        }
    }

    if (auto* prefs = root->Find("DevicePreferences"); prefs && prefs->IsObject()) {
        for (const auto& [id, value] : std::get<json::Object>(prefs->data)) {
            if (!value.IsObject()) continue;
            DevicePreference p;
            if (auto* v = value.Find("IsVisibleInTray"); v && v->IsBool()) p.isVisibleInTray = std::get<bool>(v->data);
            if (auto* v = value.Find("Priority"); v && v->IsNumber()) p.priority = ToInt(std::get<double>(v->data));
            if (auto* v = value.Find("CustomDisplayName"); v && v->IsString()) p.customDisplayName = std::get<std::string>(v->data);
            if (auto* v = value.Find("TypeOverride"); v && v->IsNumber()) p.typeOverride = ToDeviceType(std::get<double>(v->data));
            s.devicePreferences[id] = p;
        }
    }
}

bool SettingsStore::Save() const {
    if (keepBrokenFile_) return false;
    json::Object prefs;
    for (const auto& [id, p] : settings_.devicePreferences) {
        json::Object o;
        o.emplace_back("IsVisibleInTray", Bool(p.isVisibleInTray));
        o.emplace_back("Priority", Num(p.priority));
        o.emplace_back("CustomDisplayName", p.customDisplayName ? Str(*p.customDisplayName) : json::Value{nullptr});
        o.emplace_back("TypeOverride", p.typeOverride ? Num(static_cast<int>(*p.typeOverride)) : json::Value{nullptr});
        prefs.emplace_back(id, json::Value{o});
    }

    const AppSettings& s = settings_;
    json::Object root;
    root.emplace_back("RefreshIntervalSeconds", Num(s.refreshIntervalSeconds));
    root.emplace_back("StartWithWindows", Bool(s.startWithWindows));
    root.emplace_back("StartMinimized", Bool(s.startMinimized));
    root.emplace_back("NotifyLowBattery", Bool(s.notifyLowBattery));
    root.emplace_back("NotifyCriticalBattery", Bool(s.notifyCriticalBattery));
    root.emplace_back("NotifyConnected", Bool(s.notifyConnected));
    root.emplace_back("NotifyDisconnected", Bool(s.notifyDisconnected));
    root.emplace_back("MaxTrayIcons", Num(s.maxTrayIcons));
    root.emplace_back("PromoteTrayIcons", Bool(s.promoteTrayIcons));
    root.emplace_back("Theme", Str(s.theme));
    root.emplace_back("UseWindowsTransparency", Bool(s.useWindowsTransparency));
    root.emplace_back("SurfaceTransparency", Num(s.surfaceTransparency));
    json::Object anchors;
    for (const auto& [layout, anchor] : s.trayAnchors) {
        json::Object o;
        o.emplace_back("X", Num(anchor.x));
        o.emplace_back("Y", Num(anchor.y));
        anchors.emplace_back(layout, json::Value{o});
    }
    root.emplace_back("TrayAnchors", json::Value{anchors});
    root.emplace_back("DevicePreferences", json::Value{prefs});

    std::error_code ec;
    fs::create_directories(fs::path(path_).parent_path(), ec);

    // Write a temp file, then rename it over the old one: a crash never leaves a half-written file
    const fs::path tmp = path_ + ".tmp";
    {
        std::ofstream out(tmp, std::ios::binary | std::ios::trunc);
        if (!out) return false;
        out << json::Serialize(json::Value{root});
        out.flush();
        if (!out) return false;
    }
    if (!FlushToDisk(tmp)) return false;
    fs::rename(tmp, path_, ec);
    return !ec;
}

}  // namespace batto
