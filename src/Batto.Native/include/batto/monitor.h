#pragma once
#include <functional>
#include <map>
#include <optional>
#include <string>
#include <vector>

#include "batto/device.h"
#include "batto/notifications.h"
#include "batto/settings.h"

namespace batto {

// Holds the device list and applies readings. Port of BatteryMonitor (C#) minus the threads and the OS calls.
// Not thread-safe: call from the UI thread only.
class DeviceMonitor {
public:
    using ChangedFn = std::function<void()>;

    DeviceMonitor(SettingsStore& store, NotificationManager& notifications);

    void SetChangedCallback(ChangedFn fn) { changed_ = std::move(fn); }

    // Device events from the platform layer.
    void OnDiscovered(DeviceInfo device);          // new device, or a known one reported again
    void OnUpdated(const std::string& id, std::optional<bool> isConnected, std::optional<BatteryReading> reading);
    void OnRemoved(const std::string& id);

    // Battery answer for one device (null when the device did not answer).
    void ApplyQueryResult(const std::string& id, std::optional<BatteryReading> reading);
    // Logitech answers keep a grace period: a silent poll alone does not disconnect the device.
    void ApplyLogitechResult(const std::string& id, std::optional<int> level, std::chrono::system_clock::time_point now);

    // Settings changes made by the user.
    void SetTrayVisibility(const std::string& id, bool visible);
    void SetType(const std::string& id, DeviceType type);
    void SetPriority(const std::string& id, int priority);

    // Views
    std::vector<const DeviceInfo*> OrderedDevices() const;        // priority, connected first, name
    std::vector<const DeviceInfo*> DevicesForTray() const;        // connected and shown in tray
    const DeviceInfo* Find(const std::string& id) const;
    std::vector<std::string> Ids() const;

private:
    DeviceInfo* FindMutable(const std::string& id);
    void ApplyPreferences(DeviceInfo& d) const;
    void ApplyReading(DeviceInfo& d, const BatteryReading& reading);
    void Changed() { if (changed_) changed_(); }

    SettingsStore& store_;
    NotificationManager& notifications_;
    std::map<std::string, DeviceInfo> devices_;
    ChangedFn changed_;
};

}  // namespace batto
