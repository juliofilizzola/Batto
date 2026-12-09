#include "batto/linux/bluez_model.h"

#include <cctype>

#include "batto/device_classifier.h"

namespace batto::lx {
namespace {

// Property and interface names, as BlueZ publishes them on the system bus.
constexpr std::string_view kDeviceInterface = "org.bluez.Device1";
constexpr std::string_view kBatteryInterface = "org.bluez.Battery1";
constexpr std::string_view kAddressKey = "Address";
constexpr std::string_view kAliasKey = "Alias";
constexpr std::string_view kNameKey = "Name";
constexpr std::string_view kIconKey = "Icon";
constexpr std::string_view kPairedKey = "Paired";
constexpr std::string_view kConnectedKey = "Connected";
constexpr std::string_view kPercentageKey = "Percentage";

template <typename T>
std::optional<T> Get(const PropMap& props, std::string_view key) {
    auto it = props.find(std::string(key));
    if (it == props.end()) return std::nullopt;
    if (const T* value = std::get_if<T>(&it->second)) return *value;
    return std::nullopt;
}

bool EqualsIgnoreCase(std::string_view a, std::string_view b) {
    if (a.size() != b.size()) return false;
    for (size_t i = 0; i < a.size(); ++i) {
        if (std::toupper(static_cast<unsigned char>(a[i])) != std::toupper(static_cast<unsigned char>(b[i]))) {
            return false;
        }
    }
    return true;
}

}  // namespace

std::string DeviceIdFor(std::string_view address) {
    std::string id(kBluezIdPrefix);
    for (char c : address) id += static_cast<char>(std::toupper(static_cast<unsigned char>(c)));
    return id;
}

std::optional<std::string> AddressFromId(std::string_view id) {
    if (id.substr(0, kBluezIdPrefix.size()) != kBluezIdPrefix) return std::nullopt;
    return std::string(id.substr(kBluezIdPrefix.size()));
}

std::optional<DeviceType> MapBluezIcon(std::string_view icon) {
    if (icon == "audio-headset") return DeviceType::Headset;
    if (icon == "audio-headphones") return DeviceType::Headphones;
    if (icon == "audio-card" || icon == "audio-speakers") return DeviceType::Speaker;
    if (icon == "input-mouse") return DeviceType::Mouse;
    if (icon == "input-keyboard") return DeviceType::Keyboard;
    if (icon == "input-gaming") return DeviceType::Gamepad;
    if (icon == "input-tablet") return DeviceType::Pen;
    if (icon == "phone") return DeviceType::Phone;
    return std::nullopt;
}

std::optional<DeviceInfo> ToDeviceInfo(const BluezSnapshot& snapshot) {
    if (!snapshot.paired) return std::nullopt;

    std::optional<DeviceType> fromIcon;
    if (snapshot.icon) fromIcon = MapBluezIcon(*snapshot.icon);

    DeviceInfo device;
    device.id = DeviceIdFor(snapshot.address);
    device.name = snapshot.name;
    device.isConnected = snapshot.connected;
    device.type = fromIcon.value_or(ClassifyDeviceType(snapshot.name));
    return device;
}

void BluezRegistry::InterfacesAdded(const std::string& path, const std::map<std::string, PropMap>& interfaces) {
    for (const auto& [iface, props] : interfaces) {
        if (iface == kDeviceInterface) ApplyDevice(path, props);
        if (iface == kBatteryInterface) ApplyBattery(path, props);
    }
    Publish(path);
}

void BluezRegistry::PropertiesChanged(const std::string& path, const std::string& interface,
                                      const PropMap& changed, const std::vector<std::string>& /*invalidated*/) {
    if (interface == kDeviceInterface) ApplyDevice(path, changed);
    if (interface == kBatteryInterface) ApplyBattery(path, changed);
    Publish(path);
}

void BluezRegistry::InterfacesRemoved(const std::string& path, const std::vector<std::string>& interfaces) {
    bool deviceRemoved = false;
    for (const auto& iface : interfaces) {
        if (iface == kDeviceInterface) deviceRemoved = true;
        if (iface == kBatteryInterface) {
            if (auto it = devices_.find(path); it != devices_.end()) it->second.batteryLevel.reset();
        }
    }

    if (deviceRemoved) {
        if (devices_.erase(path) > 0 && removed_) removed_(path);
        return;
    }
    Publish(path);
}

void BluezRegistry::Clear() {
    std::vector<std::string> paths;
    paths.reserve(devices_.size());
    for (const auto& [path, state] : devices_) paths.push_back(path);
    devices_.clear();
    if (removed_) {
        for (const auto& path : paths) removed_(path);
    }
}

std::optional<int> BluezRegistry::BatteryLevelFor(std::string_view address) const {
    for (const auto& [path, state] : devices_) {
        if (EqualsIgnoreCase(state.address, address)) return state.batteryLevel;
    }
    return std::nullopt;
}

void BluezRegistry::ApplyDevice(const std::string& path, const PropMap& props) {
    State& state = devices_[path];  // a battery can arrive before its device
    if (auto v = Get<std::string>(props, kAddressKey)) state.address = *v;
    if (auto v = Get<std::string>(props, kAliasKey)) state.alias = *v;
    if (auto v = Get<std::string>(props, kNameKey)) state.name = *v;
    if (auto v = Get<std::string>(props, kIconKey)) state.icon = *v;
    if (auto v = Get<bool>(props, kPairedKey)) state.paired = *v;
    if (auto v = Get<bool>(props, kConnectedKey)) state.connected = *v;
}

void BluezRegistry::ApplyBattery(const std::string& path, const PropMap& props) {
    State& state = devices_[path];
    if (auto v = Get<uint8_t>(props, kPercentageKey)) state.batteryLevel = *v;
}

void BluezRegistry::Publish(const std::string& path) {
    auto it = devices_.find(path);
    // Nothing to report until the Device1 interface has told us the address.
    if (it == devices_.end() || it->second.address.empty() || !changed_) return;

    const State& state = it->second;
    BluezSnapshot snapshot;
    snapshot.path = path;
    snapshot.address = state.address;
    snapshot.name = !state.alias.empty() ? state.alias : (!state.name.empty() ? state.name : state.address);
    snapshot.icon = state.icon;
    snapshot.paired = state.paired;
    snapshot.connected = state.connected;
    snapshot.batteryLevel = state.batteryLevel;
    changed_(snapshot);
}

}  // namespace batto::lx
