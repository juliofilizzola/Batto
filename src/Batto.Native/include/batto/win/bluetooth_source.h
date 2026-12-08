#pragma once
#include <chrono>
#include <functional>
#include <memory>
#include <optional>
#include <string>
#include <vector>

#include "batto/device.h"

namespace batto::win {

// Windows Bluetooth side: DeviceWatcher events, PnP battery properties and GATT Battery Service (0x180F).
// Port of BluetoothManager, PnpBatteryReader, GattBatteryReader and WindowsBatteryReader (C#).
// Callbacks run on the UI thread: they are handed to `post`, which must be thread-safe.
class BluetoothSource {
public:
    using Post = std::function<void(std::function<void()>)>;
    using DeviceFn = std::function<void(DeviceInfo)>;
    using UpdateFn = std::function<void(const std::string& id, std::optional<bool> connected, std::optional<BatteryReading>)>;
    using RemoveFn = std::function<void(const std::string& id)>;
    using GattPushFn = std::function<void(const std::string& id, int level)>;

    explicit BluetoothSource(Post post);
    ~BluetoothSource();
    BluetoothSource(const BluetoothSource&) = delete;
    BluetoothSource& operator=(const BluetoothSource&) = delete;

    void OnDiscovered(DeviceFn fn) { discovered_ = std::move(fn); }
    void OnUpdated(UpdateFn fn) { updated_ = std::move(fn); }
    void OnRemoved(RemoveFn fn) { removed_ = std::move(fn); }
    void OnGattPushed(GattPushFn fn) { gattPushed_ = std::move(fn); }

    void Start();
    void Stop();

    // Battery chain used by the monitor: PnP property, then the service node with the same address, then GATT.
    // Blocking: call from a worker thread.
    std::optional<BatteryReading> ReadBattery(const std::string& id, std::chrono::milliseconds timeout);

    // Drops the GATT connection of a device that was removed or is no longer used.
    void Forget(const std::string& id);

    // Address helpers (port of the C# regexes), exposed for tests.
    static std::optional<std::string> ExtractClassicAddress(const std::string& id);
    static std::optional<std::string> ExtractLeAddress(const std::string& id);
    static std::optional<std::string> ExtractServiceNodeAddress(const std::string& nodeId);

private:
    struct Impl;
    Post post_;
    DeviceFn discovered_;
    UpdateFn updated_;
    RemoveFn removed_;
    GattPushFn gattPushed_;
    std::unique_ptr<Impl> impl_;
};

}  // namespace batto::win
