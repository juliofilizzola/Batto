#pragma once
#include <functional>
#include <map>
#include <string>

#include "batto/device.h"
#include "batto/settings.h"

namespace batto {

struct NotificationPayload {
    std::string title;
    std::string message;
    bool isWarning = false;
};

// Port of NotificationManager (C#): one alert per low/critical episode, debounced connection changes.
class NotificationManager {
public:
    using Sink = std::function<void(const NotificationPayload&)>;

    NotificationManager(const AppSettings& settings, Sink sink);

    void CheckBatteryAlerts(const DeviceInfo& device);
    void NotifyConnectionChanged(const DeviceInfo& device, bool isConnected);
    // Drops the state kept for a device that was removed, so the maps do not grow forever
    void Forget(const std::string& id);

private:
    struct ConnectionState {
        bool isConnected;
        Clock::time_point lastTime;
    };

    void Send(NotificationPayload payload);

    const AppSettings& settings_;
    Sink sink_;
    std::map<std::string, bool> alertedLow_;
    std::map<std::string, bool> alertedCritical_;
    std::map<std::string, ConnectionState> lastConnection_;
};

}  // namespace batto
