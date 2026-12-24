#pragma once
#include <map>
#include <optional>
#include <string>
#include <string_view>

#include "batto/battery.h"

namespace batto {

// Per-device choices. Field names match the settings.json written by earlier versions, so existing files keep working.
struct DevicePreference {
    bool isVisibleInTray = true;
    int priority = 0;
    std::optional<std::string> customDisplayName;
    std::optional<DeviceType> typeOverride;
};

// Linux: where the Batto tray icon was clicked, in global logical pixels.
struct TrayAnchor {
    int x = 0;
    int y = 0;
};

struct AppSettings {
    int refreshIntervalSeconds = 60;
    bool startWithWindows = false;
    bool startMinimized = true;
    bool notifyLowBattery = true;
    bool notifyCriticalBattery = true;
    bool notifyConnected = true;
    bool notifyDisconnected = true;
    int maxTrayIcons = 6;
    bool promoteTrayIcons = true;
    std::string theme = "System";
    bool useWindowsTransparency = false;
    int surfaceTransparency = 30;
    // Linux: last click on the icon per screen layout ("1242x698"), so the hover works after a restart and after
    // switching monitors: the icon sits at a different place on each layout.
    std::map<std::string, TrayAnchor> trayAnchors;
    std::map<std::string, DevicePreference> devicePreferences;  // keyed by device id, exact match
};

// Loads and saves settings.json. Missing or broken files fall back to defaults; a broken file is renamed to
// settings.json.bad first, so saving the defaults never destroys it.
class SettingsStore {
public:
    explicit SettingsStore(std::string filePath);

    const AppSettings& Settings() const { return settings_; }
    AppSettings& Mutable() { return settings_; }

    void Load();
    bool Save() const;

    static std::string DefaultPath();  // Windows: %APPDATA%\Batto\settings.json; Linux: $XDG_CONFIG_HOME or ~/.config
    // Linux path rule, testable without touching the environment: <xdg>/Batto/settings.json.
    static std::string PathFromEnv(std::string_view xdgConfigHome, std::string_view home);

private:
    std::string path_;
    AppSettings settings_;
    bool keepBrokenFile_ = false;  // a broken file could not be moved aside: Save must not overwrite it
};

}  // namespace batto
