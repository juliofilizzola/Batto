#pragma once
#include <cstdint>
#include <functional>
#include <map>
#include <optional>
#include <string>
#include <string_view>
#include <variant>
#include <vector>

#include "batto/device.h"

namespace batto::lx {

// Core ids for BlueZ devices. Same format as the C# BlueZIds, so saved preferences keep matching.
inline constexpr std::string_view kBluezIdPrefix = "bluez:";
// Source label shown with a BlueZ battery value. Same text as the C# BlueZNames.BatterySourceLabel.
inline constexpr std::string_view kBluezBatterySource = "BlueZ (Battery1)";

std::string DeviceIdFor(std::string_view address);  // "bluez:" + address in upper case
std::optional<std::string> AddressFromId(std::string_view id);

// Device type from the freedesktop icon name that BlueZ reports (Device1.Icon).
std::optional<DeviceType> MapBluezIcon(std::string_view icon);

// Typed D-Bus values as BlueZ sends them: strings, booleans and bytes (Percentage).
using PropValue = std::variant<std::string, bool, uint8_t>;
using PropMap = std::map<std::string, PropValue>;

// One BlueZ device as the registry sees it. `name` is Alias, then Name, then the address.
struct BluezSnapshot {
    std::string path;
    std::string address;
    std::string name;
    std::optional<std::string> icon;
    bool paired = false;
    bool connected = false;
    std::optional<int> batteryLevel;
};

// Core device for a paired snapshot; nullopt when the device is not paired. Battery is not set here.
std::optional<DeviceInfo> ToDeviceInfo(const BluezSnapshot& snapshot);

// Keeps the BlueZ devices in memory, fed by ObjectManager and PropertiesChanged signals.
// Not thread-safe: call from the loop thread only.
class BluezRegistry {
public:
    using ChangedFn = std::function<void(const BluezSnapshot&)>;
    using RemovedFn = std::function<void(const std::string& path)>;

    void OnChanged(ChangedFn fn) { changed_ = std::move(fn); }
    void OnRemoved(RemovedFn fn) { removed_ = std::move(fn); }

    // org.freedesktop.DBus.ObjectManager.InterfacesAdded, and one entry of GetManagedObjects.
    void InterfacesAdded(const std::string& path, const std::map<std::string, PropMap>& interfaces);
    // org.freedesktop.DBus.Properties.PropertiesChanged. Invalidated properties are ignored.
    void PropertiesChanged(const std::string& path, const std::string& interface, const PropMap& changed,
                           const std::vector<std::string>& invalidated);
    // org.freedesktop.DBus.ObjectManager.InterfacesRemoved.
    void InterfacesRemoved(const std::string& path, const std::vector<std::string>& interfaces);

    // BlueZ went away (org.bluez lost its owner): forgets every device, reporting each one as removed.
    void Clear();

    // Battery of the device with this address, or nullopt when BlueZ does not expose one.
    std::optional<int> BatteryLevelFor(std::string_view address) const;

private:
    struct State {
        std::string address;
        std::string alias;
        std::string name;
        std::optional<std::string> icon;
        bool paired = false;
        bool connected = false;
        std::optional<int> batteryLevel;
    };

    void ApplyDevice(const std::string& path, const PropMap& props);
    void ApplyBattery(const std::string& path, const PropMap& props);
    void Publish(const std::string& path);

    std::map<std::string, State> devices_;  // keyed by object path
    ChangedFn changed_;
    RemovedFn removed_;
};

}  // namespace batto::lx
