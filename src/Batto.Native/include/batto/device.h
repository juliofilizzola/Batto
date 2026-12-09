#pragma once
#include <chrono>
#include <optional>
#include <string>

#include "batto/battery.h"

namespace batto {

using Clock = std::chrono::steady_clock;  // never jumps with NTP or manual clock changes

// One paired device as the tray and the window see it. Device model without the UI parts.
struct DeviceInfo {
    std::string id;
    std::string name = "Dispositivo Bluetooth";
    DeviceType type = DeviceType::Generic;
    bool isConnected = false;
    std::optional<int> batteryLevel;
    bool hasBatteryInfo = false;
    std::string batterySource;
    std::optional<Clock::time_point> lastUpdated;
    bool isTrayVisible = true;
    int priority = 0;
};

struct BatteryReading {
    int level;
    std::string source;
};

}  // namespace batto
