#pragma once
#include <functional>
#include <map>
#include <optional>
#include <string>
#include <vector>

#include "batto/device.h"
#include "batto/linux/bluez_model.h"
#include "batto/linux/loop.h"

// Opaque sd-bus handles.
struct sd_bus_slot;
struct sd_bus_message;
struct sd_bus_error;

namespace batto::lx {

// Paired BlueZ devices as core devices, from the system bus.
// Must run on the loop thread. Destroy it before the Bus it was started on.
class BluezSource {
public:
    using DiscoveredFn = std::function<void(DeviceInfo)>;
    using UpdatedFn = std::function<void(const std::string& id, std::optional<bool> connected,
                                         std::optional<BatteryReading> battery)>;
    using RemovedFn = std::function<void(const std::string& id)>;

    explicit BluezSource(Bus& systemBus);
    ~BluezSource();
    BluezSource(const BluezSource&) = delete;
    BluezSource& operator=(const BluezSource&) = delete;

    void OnDiscovered(DiscoveredFn fn) { discovered_ = std::move(fn); }
    void OnUpdated(UpdatedFn fn) { updated_ = std::move(fn); }
    void OnRemoved(RemovedFn fn) { removed_ = std::move(fn); }

    // Subscribes to BlueZ signals first, then loads the managed objects. Throws when a subscription fails.
    void Start();
    void Stop();

    // Battery from BlueZ's registry. Only reads memory, never blocks.
    std::optional<BatteryReading> ReadBattery(const std::string& id) const;

    // Forgets the last battery value pushed for this device, so the next reading is sent again.
    void Forget(const std::string& id);

private:
    struct Known {
        std::string id;
        std::string name;
        DeviceType type = DeviceType::Generic;
        bool connected = false;
        std::optional<int> battery;
    };

    static int OnInterfacesAdded(sd_bus_message* m, void* userdata, sd_bus_error* error);
    static int OnInterfacesRemoved(sd_bus_message* m, void* userdata, sd_bus_error* error);
    static int OnPropertiesChanged(sd_bus_message* m, void* userdata, sd_bus_error* error);
    static int OnNameOwnerChanged(sd_bus_message* m, void* userdata, sd_bus_error* error);
    static int OnManagedObjects(sd_bus_message* m, void* userdata, sd_bus_error* error);

    void Subscribe(const char* sender, const char* path, const char* iface, const char* member,
                   int (*callback)(sd_bus_message*, void*, sd_bus_error*));
    void LoadManagedObjects();
    void HandleSnapshot(const BluezSnapshot& snapshot);
    void HandleRemoved(const std::string& path);

    Bus& bus_;
    BluezRegistry registry_;
    std::map<std::string, Known> known_;  // keyed by object path
    std::vector<sd_bus_slot*> slots_;
    sd_bus_slot* managedObjectsCall_ = nullptr;  // pending GetManagedObjects; Stop cancels it
    DiscoveredFn discovered_;
    UpdatedFn updated_;
    RemovedFn removed_;
};

}  // namespace batto::lx
