#include <filesystem>
#include <fstream>
#include <string>
#include <vector>

#include "batto/json.h"
#include "batto/monitor.h"
#include "batto/notifications.h"
#include "batto/settings.h"
#include "check.h"

using namespace batto;
namespace fs = std::filesystem;

namespace {

fs::path TempFile(const char* name) {
    fs::path p = fs::temp_directory_path() / ("batto_test_" + std::string(name));
    std::error_code ec;
    fs::remove(p, ec);
    return p;
}

void TestJson() {
    auto v = json::Parse(R"({"A": 1, "B": [true, null, "x\u00e9"], "C": {"D": -2.5}})");
    CHECK(v && v->IsObject());
    CHECK(v->Find("A") && std::get<double>(v->Find("A")->data) == 1.0);
    CHECK(v->Find("B") && std::get<json::Array>(v->Find("B")->data).size() == 3);
    CHECK(!json::Parse("{\"A\": }").has_value());
    CHECK(!json::Parse("[1, 2").has_value());
    auto round = json::Parse(json::Serialize(*v));
    CHECK(round && round->Find("C") != nullptr);
}

void TestSettingsRoundTrip() {
    fs::path file = TempFile("settings.json");
    {
        std::ofstream out(file);
        out << R"({"RefreshIntervalSeconds": 120, "Theme": "Dark", "MaxTrayIcons": 3,
                   "DevicePreferences": {"dev-1": {"IsVisibleInTray": false, "Priority": 5,
                   "CustomDisplayName": "Mouse", "TypeOverride": 4}}})";
    }
    SettingsStore store(file.string());
    CHECK(store.Settings().refreshIntervalSeconds == 120);
    CHECK(store.Settings().theme == "Dark");
    CHECK(store.Settings().maxTrayIcons == 3);
    CHECK(store.Settings().notifyConnected);  // default kept
    const auto& pref = store.Settings().devicePreferences.at("dev-1");
    CHECK(!pref.isVisibleInTray && pref.priority == 5);
    CHECK(pref.typeOverride && *pref.typeOverride == DeviceType::Mouse);

    CHECK(store.Save());
    SettingsStore again(file.string());
    CHECK(again.Settings().refreshIntervalSeconds == 120);
    CHECK(again.Settings().devicePreferences.at("dev-1").priority == 5);
    CHECK(!fs::exists(file.string() + ".tmp"));  // the temp file is renamed, not left behind
    fs::remove(file);
}

void TestSettingsMissingFileUsesDefaults() {
    SettingsStore store(TempFile("missing.json").string());
    CHECK(store.Settings().refreshIntervalSeconds == 60);
    CHECK(store.Settings().startMinimized);
}

void TestLowBatteryAlertOncePerEpisode() {
    AppSettings settings;
    std::vector<NotificationPayload> sent;
    NotificationManager nm(settings, [&](const NotificationPayload& p) { sent.push_back(p); });

    DeviceInfo d{.id = "a", .name = "Mouse", .isConnected = true, .batteryLevel = 15};
    nm.CheckBatteryAlerts(d);
    nm.CheckBatteryAlerts(d);
    CHECK(sent.size() == 1 && sent[0].title == "Bateria Baixa");

    d.batteryLevel = 5;  // critical, a separate episode
    nm.CheckBatteryAlerts(d);
    CHECK(sent.size() == 2 && sent[1].title == "Bateria Crítica!" && sent[1].isWarning);

    d.batteryLevel = 90;  // recharged: alerts re-arm
    nm.CheckBatteryAlerts(d);
    d.batteryLevel = 15;
    nm.CheckBatteryAlerts(d);
    CHECK(sent.size() == 3);
}

void TestMonitorTrayViewAndPriority() {
    fs::path file = TempFile("monitor.json");
    SettingsStore store(file.string());
    AppSettings settings;
    NotificationManager nm(store.Settings(), nullptr);
    DeviceMonitor monitor(store, nm);

    monitor.OnDiscovered({.id = "a", .name = "Alpha", .isConnected = true, .batteryLevel = 50, .hasBatteryInfo = true});
    monitor.OnDiscovered({.id = "b", .name = "Beta", .isConnected = true, .batteryLevel = 70, .hasBatteryInfo = true});
    monitor.OnDiscovered({.id = "c", .name = "Gamma", .isConnected = false});

    monitor.SetPriority("b", 9);
    monitor.SetTrayVisibility("a", false);

    auto tray = monitor.DevicesForTray();
    CHECK(tray.size() == 1 && tray[0]->id == "b");

    auto ordered = monitor.OrderedDevices();
    CHECK(ordered.size() == 3 && ordered[0]->id == "b");
    CHECK(ordered[2]->id == "c");  // disconnected goes last
    fs::remove(file);
}

void TestLogitechGraceKeepsConnected() {
    fs::path file = TempFile("logi.json");
    SettingsStore store(file.string());
    NotificationManager nm(store.Settings(), nullptr);
    DeviceMonitor monitor(store, nm);

    auto now = Clock::now();
    monitor.OnDiscovered({.id = "logitech:C52B:1", .name = "MX", .isConnected = true});
    monitor.ApplyLogitechResult("logitech:C52B:1", 60, now);
    CHECK(monitor.Find("logitech:C52B:1")->batteryLevel == 60);

    // A silent poll within the grace period keeps it connected
    monitor.ApplyLogitechResult("logitech:C52B:1", std::nullopt, now + std::chrono::minutes(2));
    CHECK(monitor.Find("logitech:C52B:1")->isConnected);

    monitor.ApplyLogitechResult("logitech:C52B:1", std::nullopt, now + std::chrono::minutes(10));
    CHECK(!monitor.Find("logitech:C52B:1")->isConnected);
    fs::remove(file);
}

// First sighting, then a quick disconnect and reconnect: the disconnect must show, the reconnect must not
void TestQuickDisconnectIsAnnounced() {
    AppSettings settings;
    std::vector<NotificationPayload> sent;
    NotificationManager nm(settings, [&](const NotificationPayload& p) { sent.push_back(p); });
    DeviceInfo d;
    d.id = "dev-quick";
    d.name = "Mouse";
    nm.NotifyConnectionChanged(d, true);
    nm.NotifyConnectionChanged(d, false);
    nm.NotifyConnectionChanged(d, true);
    CHECK(sent.size() == 2);
}

// Unpairing a device that was already off is not a disconnection; unpairing a connected one is.
void TestRemovingDisconnectedDeviceIsSilent() {
    fs::path file = TempFile("removed.json");
    SettingsStore store(file.string());
    std::vector<NotificationPayload> sent;
    NotificationManager nm(store.Settings(), [&](const NotificationPayload& p) { sent.push_back(p); });
    DeviceMonitor monitor(store, nm);
    monitor.OnDiscovered({.id = "off", .name = "Fone", .isConnected = false});
    monitor.OnDiscovered({.id = "on", .name = "Mouse", .isConnected = true});

    monitor.OnRemoved("off");
    CHECK(sent.empty());
    monitor.OnRemoved("on");
    CHECK(sent.size() == 1 && sent[0].title == "Dispositivo Desconectado");
    fs::remove(file);
}

// The flyout and the tray menu's hidden list both come from the tray visibility flag
void TestHiddenDeviceStaysHiddenAfterReload() {
    fs::path file = TempFile("hidden.json");
    {
        SettingsStore store(file.string());
        NotificationManager nm(store.Settings(), nullptr);
        DeviceMonitor monitor(store, nm);
        monitor.OnDiscovered({.id = "a", .name = "Alpha", .isConnected = true});
        monitor.OnDiscovered({.id = "b", .name = "Beta", .isConnected = false});
        monitor.SetTrayVisibility("a", false);
        monitor.SetTrayVisibility("b", false);

        CHECK(monitor.DevicesForTray().empty());
    }
    {
        // A new run reads the saved preference when the device is seen again
        SettingsStore store(file.string());
        NotificationManager nm(store.Settings(), nullptr);
        DeviceMonitor monitor(store, nm);
        monitor.OnDiscovered({.id = "a", .name = "Alpha", .isConnected = true});
        CHECK(!monitor.Find("a")->isTrayVisible);
        CHECK(monitor.DevicesForTray().empty());
    }
    fs::remove(file);
}

// Showing a hidden device again puts it back on the tray; a hidden disconnected device still lists as hidden
void TestShowAgainReturnsToTray() {
    fs::path file = TempFile("show.json");
    SettingsStore store(file.string());
    NotificationManager nm(store.Settings(), nullptr);
    DeviceMonitor monitor(store, nm);
    monitor.OnDiscovered({.id = "a", .name = "Alpha", .isConnected = true});
    monitor.OnDiscovered({.id = "c", .name = "Gamma", .isConnected = false});

    monitor.SetTrayVisibility("a", false);
    monitor.SetTrayVisibility("c", false);
    CHECK(monitor.DevicesForTray().empty());

    int hidden = 0;
    for (const DeviceInfo* d : monitor.OrderedDevices()) {
        if (!d->isTrayVisible) ++hidden;
    }
    CHECK(hidden == 2);

    monitor.SetTrayVisibility("a", true);
    auto tray = monitor.DevicesForTray();
    CHECK(tray.size() == 1 && tray[0]->id == "a");
    fs::remove(file);
}

}  // namespace

void RunMonitorTests() {
    TestJson();
    TestSettingsRoundTrip();
    TestSettingsMissingFileUsesDefaults();
    TestLowBatteryAlertOncePerEpisode();
    TestMonitorTrayViewAndPriority();
    TestLogitechGraceKeepsConnected();
    TestQuickDisconnectIsAnnounced();
    TestRemovingDisconnectedDeviceIsSilent();
    TestHiddenDeviceStaysHiddenAfterReload();
    TestShowAgainReturnsToTray();
}
