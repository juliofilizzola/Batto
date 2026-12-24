#include "batto/linux/bluez_source.h"

#include <systemd/sd-bus.h>

#include <cstdint>
#include <stdexcept>
#include <string_view>

namespace batto::lx {
namespace {

constexpr const char* kBluezService = "org.bluez";
constexpr const char* kBluezRoot = "/";
constexpr const char* kObjectManagerInterface = "org.freedesktop.DBus.ObjectManager";
constexpr const char* kPropertiesInterface = "org.freedesktop.DBus.Properties";
constexpr const char* kManagedObjectsMember = "GetManagedObjects";
constexpr const char* kBusService = "org.freedesktop.DBus";
constexpr const char* kBusPath = "/org/freedesktop/DBus";
constexpr const char* kNameOwnerChangedMember = "NameOwnerChanged";
constexpr const char* kVariantSignatureBool = "b";
constexpr const char* kVariantSignatureString = "s";
constexpr const char* kVariantSignatureByte = "y";

// Reads one a{sv} at the current position. Keeps string, bool and byte values; other types are skipped.
bool ReadPropMap(sd_bus_message* m, PropMap& out) {
    if (sd_bus_message_enter_container(m, 'a', "{sv}") <= 0) return false;
    for (;;) {
        int entered = sd_bus_message_enter_container(m, 'e', "sv");
        if (entered < 0) return false;
        if (entered == 0) break;

        const char* key = nullptr;
        if (sd_bus_message_read_basic(m, 's', &key) < 0) return false;

        char type = 0;
        const char* signature = nullptr;
        if (sd_bus_message_peek_type(m, &type, &signature) < 0) return false;
        const std::string_view valueSignature = signature ? signature : "";

        const bool known = valueSignature == kVariantSignatureString || valueSignature == kVariantSignatureBool ||
                           valueSignature == kVariantSignatureByte;
        if (!known) {
            if (sd_bus_message_skip(m, "v") < 0) return false;
        } else {
            if (sd_bus_message_enter_container(m, 'v', signature) < 0) return false;
            if (valueSignature == kVariantSignatureString) {
                const char* text = nullptr;
                if (sd_bus_message_read_basic(m, 's', &text) < 0) return false;
                out[key] = std::string(text);
            } else if (valueSignature == kVariantSignatureBool) {
                int flag = 0;
                if (sd_bus_message_read_basic(m, 'b', &flag) < 0) return false;
                out[key] = flag != 0;
            } else {
                uint8_t byte = 0;
                if (sd_bus_message_read_basic(m, 'y', &byte) < 0) return false;
                out[key] = byte;
            }
            if (sd_bus_message_exit_container(m) < 0) return false;
        }

        if (sd_bus_message_exit_container(m) < 0) return false;
    }
    return sd_bus_message_exit_container(m) >= 0;
}

// Reads one a{sa{sv}} at the current position: interface name to its properties.
bool ReadInterfaces(sd_bus_message* m, std::map<std::string, PropMap>& out) {
    if (sd_bus_message_enter_container(m, 'a', "{sa{sv}}") <= 0) return false;
    for (;;) {
        int entered = sd_bus_message_enter_container(m, 'e', "sa{sv}");
        if (entered < 0) return false;
        if (entered == 0) break;

        const char* iface = nullptr;
        if (sd_bus_message_read_basic(m, 's', &iface) < 0) return false;
        PropMap props;
        if (!ReadPropMap(m, props)) return false;
        out[iface] = std::move(props);

        if (sd_bus_message_exit_container(m) < 0) return false;
    }
    return sd_bus_message_exit_container(m) >= 0;
}

// Reads an as at the current position.
bool ReadStrings(sd_bus_message* m, std::vector<std::string>& out) {
    if (sd_bus_message_enter_container(m, 'a', "s") <= 0) return false;
    while (sd_bus_message_at_end(m, 0) == 0) {
        const char* text = nullptr;
        if (sd_bus_message_read_basic(m, 's', &text) < 0) return false;
        out.emplace_back(text);
    }
    return sd_bus_message_exit_container(m) >= 0;
}

}  // namespace

BluezSource::BluezSource(Bus& systemBus) : bus_(systemBus) {
    registry_.OnChanged([this](const BluezSnapshot& snapshot) { HandleSnapshot(snapshot); });
    registry_.OnRemoved([this](const std::string& path) { HandleRemoved(path); });
}

BluezSource::~BluezSource() {
    Stop();
}

void BluezSource::Subscribe(const char* sender, const char* path, const char* iface, const char* member,
                            int (*callback)(sd_bus_message*, void*, sd_bus_error*)) {
    sd_bus_slot* slot = nullptr;
    if (sd_bus_match_signal(bus_.Raw(), &slot, sender, path, iface, member, callback, this) < 0) {
        throw std::runtime_error(std::string("sd_bus_match_signal failed: ") + member);
    }
    slots_.push_back(slot);
}

void BluezSource::Start() {
    Subscribe(kBluezService, nullptr, kObjectManagerInterface, "InterfacesAdded", OnInterfacesAdded);
    Subscribe(kBluezService, nullptr, kObjectManagerInterface, "InterfacesRemoved", OnInterfacesRemoved);
    Subscribe(kBluezService, nullptr, kPropertiesInterface, "PropertiesChanged", OnPropertiesChanged);
    Subscribe(kBusService, kBusPath, kBusService, kNameOwnerChangedMember, OnNameOwnerChanged);
    LoadManagedObjects();
}

void BluezSource::Stop() {
    for (sd_bus_slot* slot : slots_) sd_bus_slot_unref(slot);
    slots_.clear();
    // Unreferencing a pending call cancels its reply, so it cannot reach this object after it is gone.
    sd_bus_slot_unref(managedObjectsCall_);
    managedObjectsCall_ = nullptr;
}

void BluezSource::LoadManagedObjects() {
    // A BlueZ restart reloads while the previous call's slot is still held: release it, or each restart leaks one.
    sd_bus_slot_unref(managedObjectsCall_);
    managedObjectsCall_ = nullptr;
    int r = sd_bus_call_method_async(bus_.Raw(), &managedObjectsCall_, kBluezService, kBluezRoot,
                                     kObjectManagerInterface, kManagedObjectsMember, OnManagedObjects, this, "");
    if (r < 0) throw std::runtime_error("GetManagedObjects call failed");
}

std::optional<BatteryReading> BluezSource::ReadBattery(const std::string& id) const {
    auto address = AddressFromId(id);
    if (!address) return std::nullopt;
    auto level = registry_.BatteryLevelFor(*address);
    if (!level) return std::nullopt;
    return BatteryReading{*level, std::string(kBluezBatterySource)};
}

void BluezSource::Forget(const std::string& id) {
    for (auto& [path, known] : known_) {
        if (known.id == id) known.battery.reset();
    }
}

void BluezSource::HandleSnapshot(const BluezSnapshot& snapshot) {
    auto device = ToDeviceInfo(snapshot);
    if (!device) {
        HandleRemoved(snapshot.path);
        return;
    }

    auto it = known_.find(snapshot.path);
    if (it == known_.end()) {
        Known known;
        known.id = device->id;
        known.name = device->name;
        known.type = device->type;
        known.connected = device->isConnected;
        known_[snapshot.path] = known;
        if (discovered_) discovered_(*device);
        it = known_.find(snapshot.path);
    } else {
        Known& known = it->second;
        const bool changed = known.name != device->name || known.connected != device->isConnected ||
                             known.type != device->type;
        if (changed) {
            known.name = device->name;
            known.connected = device->isConnected;
            known.type = device->type;
            if (updated_) updated_(known.id, known.connected, std::nullopt);
        }
    }

    // Battery is pushed only when the level changes, as earlier versions did.
    Known& known = it->second;
    if (!snapshot.batteryLevel) {
        known.battery.reset();
        return;
    }
    if (known.battery == snapshot.batteryLevel) return;
    known.battery = snapshot.batteryLevel;
    if (updated_) {
        updated_(known.id, std::nullopt, BatteryReading{*snapshot.batteryLevel, std::string(kBluezBatterySource)});
    }
}

void BluezSource::HandleRemoved(const std::string& path) {
    auto it = known_.find(path);
    if (it == known_.end()) return;
    const std::string id = it->second.id;
    known_.erase(it);
    if (removed_) removed_(id);
}

int BluezSource::OnInterfacesAdded(sd_bus_message* m, void* userdata, sd_bus_error* /*error*/) {
    auto* self = static_cast<BluezSource*>(userdata);
    const char* path = nullptr;
    std::map<std::string, PropMap> interfaces;
    if (sd_bus_message_read_basic(m, 'o', &path) < 0 || !ReadInterfaces(m, interfaces)) return 0;
    self->registry_.InterfacesAdded(path, interfaces);
    return 0;
}

int BluezSource::OnInterfacesRemoved(sd_bus_message* m, void* userdata, sd_bus_error* /*error*/) {
    auto* self = static_cast<BluezSource*>(userdata);
    const char* path = nullptr;
    std::vector<std::string> interfaces;
    if (sd_bus_message_read_basic(m, 'o', &path) < 0 || !ReadStrings(m, interfaces)) return 0;
    self->registry_.InterfacesRemoved(path, interfaces);
    return 0;
}

int BluezSource::OnPropertiesChanged(sd_bus_message* m, void* userdata, sd_bus_error* /*error*/) {
    auto* self = static_cast<BluezSource*>(userdata);
    const char* iface = nullptr;
    const char* path = sd_bus_message_get_path(m);
    PropMap changed;
    if (!path || sd_bus_message_read_basic(m, 's', &iface) < 0 || !ReadPropMap(m, changed)) return 0;
    self->registry_.PropertiesChanged(path, iface, changed, {});
    return 0;
}

int BluezSource::OnNameOwnerChanged(sd_bus_message* m, void* userdata, sd_bus_error* /*error*/) {
    auto* self = static_cast<BluezSource*>(userdata);
    const char* name = nullptr;
    const char* oldOwner = nullptr;
    const char* newOwner = nullptr;
    if (sd_bus_message_read(m, "sss", &name, &oldOwner, &newOwner) < 0) return 0;
    if (std::string_view(name) != kBluezService) return 0;

    // BlueZ restarted or stopped: its objects are gone without InterfacesRemoved, so start from scratch.
    self->registry_.Clear();
    if (std::string_view(newOwner).size() > 0) self->LoadManagedObjects();
    return 0;
}

int BluezSource::OnManagedObjects(sd_bus_message* m, void* userdata, sd_bus_error* /*error*/) {
    auto* self = static_cast<BluezSource*>(userdata);
    if (sd_bus_message_is_method_error(m, nullptr)) return 0;  // BlueZ not running, or no permission

    if (sd_bus_message_enter_container(m, 'a', "{oa{sa{sv}}}") < 0) return 0;
    for (;;) {
        int entered = sd_bus_message_enter_container(m, 'e', "oa{sa{sv}}");
        if (entered <= 0) break;

        const char* path = nullptr;
        std::map<std::string, PropMap> interfaces;
        if (sd_bus_message_read_basic(m, 'o', &path) < 0 || !ReadInterfaces(m, interfaces)) return 0;
        self->registry_.InterfacesAdded(path, interfaces);

        if (sd_bus_message_exit_container(m) < 0) return 0;
    }
    return 0;
}

}  // namespace batto::lx
