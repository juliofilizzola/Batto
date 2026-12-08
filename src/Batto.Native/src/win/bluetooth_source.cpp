#include "batto/win/bluetooth_source.h"

#include <winrt/Windows.Devices.Bluetooth.GenericAttributeProfile.h>
#include <winrt/Windows.Devices.Bluetooth.h>
#include <winrt/Windows.Devices.Enumeration.h>
#include <winrt/Windows.Foundation.Collections.h>
#include <winrt/Windows.Foundation.h>
#include <winrt/Windows.Storage.Streams.h>

#include <algorithm>
#include <cctype>
#include <cmath>
#include <map>
#include <mutex>
#include <set>

#include "batto/battery.h"
#include "batto/device.h"
#include "batto/device_classifier.h"

namespace batto::win {
namespace {

namespace Enum = winrt::Windows::Devices::Enumeration;
namespace Ble = winrt::Windows::Devices::Bluetooth;
namespace Gatt = winrt::Windows::Devices::Bluetooth::GenericAttributeProfile;
namespace Streams = winrt::Windows::Storage::Streams;
namespace Foundation = winrt::Windows::Foundation;

constexpr wchar_t kPnpBatteryLevelKey[] = L"{104EA319-6EE2-4701-BD47-8DDBF425BBE5} 2";
constexpr wchar_t kPnpIsConnectedKey[] = L"{83DA6326-97A6-4088-9453-A1923F573B29} 15";
constexpr wchar_t kAepIsConnectedKey[] = L"System.Devices.Aep.IsConnected";
constexpr wchar_t kBleAepSelector[] =
    L"(System.Devices.Aep.ProtocolId:=\"{bb7bb05e-5972-42b5-94fc-76eaa7084d49}\") AND "
    L"System.Devices.Aep.IsPaired:=System.StructuredQueryType.Boolean#True";
// Selects only the Bluetooth nodes (BTHENUM and BTHLE); enumerating every PnP device cost ~10x more.
constexpr wchar_t kBluetoothNodesSelector[] = L"System.Devices.DeviceInstanceId:~<\"BTH\"";
constexpr wchar_t kClassicPairedSelector[] =
    L"System.Devices.Aep.ProtocolId:=\"{e0cbf06c-cd8b-4647-bb8a-263b43f0f974}\" AND "
    L"System.Devices.Aep.IsPaired:=System.StructuredQueryType.Boolean#True";

const std::vector<winrt::hstring>& RequiredProperties() {
    static const std::vector<winrt::hstring> props{
        kPnpBatteryLevelKey, kPnpIsConnectedKey, kAepIsConnectedKey,
        L"System.ItemNameDisplay", L"System.Devices.Aep.DeviceAddress"};
    return props;
}

winrt::Windows::Foundation::Collections::IIterable<winrt::hstring> RequiredPropertiesView() {
    return winrt::single_threaded_vector<winrt::hstring>(std::vector<winrt::hstring>(RequiredProperties())).GetView();
}

// Converts any numeric or string property value to a percent, as ParseBatteryValue does in C#.
std::optional<int> ToLevel(const winrt::Windows::Foundation::IInspectable& value) {
    auto pv = value.try_as<Foundation::IPropertyValue>();
    if (!pv) return std::nullopt;
    auto clamp = [](double v) { return static_cast<int>(std::clamp(v, 0.0, 100.0)); };
    switch (pv.Type()) {
        case Foundation::PropertyType::UInt8: return clamp(pv.GetUInt8());
        case Foundation::PropertyType::Int16: return clamp(pv.GetInt16());
        case Foundation::PropertyType::UInt16: return clamp(pv.GetUInt16());
        case Foundation::PropertyType::Int32: return clamp(pv.GetInt32());
        case Foundation::PropertyType::UInt32: return clamp(pv.GetUInt32());
        case Foundation::PropertyType::Int64: return clamp(static_cast<double>(pv.GetInt64()));
        case Foundation::PropertyType::UInt64: return clamp(static_cast<double>(pv.GetUInt64()));
        case Foundation::PropertyType::Double: return clamp(std::round(pv.GetDouble()));
        case Foundation::PropertyType::Single: return clamp(std::round(pv.GetSingle()));
        case Foundation::PropertyType::String: {
            std::string s = winrt::to_string(pv.GetString());
            s.erase(std::remove(s.begin(), s.end(), '%'), s.end());
            try { return clamp(std::stod(s)); } catch (...) { return std::nullopt; }
        }
        default: return std::nullopt;
    }
}

std::optional<bool> ToBool(const winrt::Windows::Foundation::IInspectable& value) {
    auto pv = value.try_as<Foundation::IPropertyValue>();
    if (!pv) return std::nullopt;
    switch (pv.Type()) {
        case Foundation::PropertyType::Boolean: return pv.GetBoolean();
        case Foundation::PropertyType::Int32: return pv.GetInt32() != 0;
        case Foundation::PropertyType::String: {
            std::string s = winrt::to_string(pv.GetString());
            if (s == "true" || s == "True") return true;
            if (s == "false" || s == "False") return false;
            return std::nullopt;
        }
        default: return std::nullopt;
    }
}

// Mirrors PnpBatteryReader.ExtractIsConnected: the AEP value wins over the PnP one.
template <typename Map>
std::optional<bool> ExtractIsConnected(const Map& props) {
    if (props.HasKey(kAepIsConnectedKey)) {
        if (auto v = ToBool(props.Lookup(kAepIsConnectedKey))) return v;
    }
    if (props.HasKey(kPnpIsConnectedKey)) return ToBool(props.Lookup(kPnpIsConnectedKey));
    return std::nullopt;
}

template <typename Map>
std::optional<int> ExtractBatteryLevel(const Map& props) {
    if (props.HasKey(kPnpBatteryLevelKey)) return ToLevel(props.Lookup(kPnpBatteryLevelKey));
    return std::nullopt;
}

bool IsHex(char c) { return std::isxdigit(static_cast<unsigned char>(c)) != 0; }

// "xx:xx:xx:xx:xx:xx" at position pos -> 12 upper-case hex digits without colons.
std::optional<std::string> ParseColonAddress(const std::string& s, size_t pos) {
    if (pos + 17 > s.size()) return std::nullopt;
    std::string out;
    for (size_t i = 0; i < 17; ++i) {
        char c = s[pos + i];
        if (i % 3 == 2) {
            if (c != ':') return std::nullopt;
        } else {
            if (!IsHex(c)) return std::nullopt;
            out.push_back(static_cast<char>(std::toupper(static_cast<unsigned char>(c))));
        }
    }
    return out;
}

// Matches "<prefix>[hex:]{17}-<address>" at the end of the id.
std::optional<std::string> AddressAfterPrefix(const std::string& id, const std::string& prefix) {
    size_t at = id.find(prefix);
    while (at != std::string::npos) {
        size_t p = at + prefix.size();
        bool ok = p + 17 + 1 + 17 == id.size() && id[p + 17] == '-';
        for (size_t i = 0; ok && i < 17; ++i) ok = IsHex(id[p + i]) || id[p + i] == ':';
        if (ok) return ParseColonAddress(id, p + 18);
        at = id.find(prefix, at + 1);
    }
    return std::nullopt;
}

std::string Utf8(const winrt::hstring& s) { return winrt::to_string(s); }

using Deadline = std::chrono::steady_clock::time_point;

// Waits for a WinRT async call until the deadline. A call that is late is cancelled and gives nullopt.
template <typename TOp>
auto AwaitUntil(const TOp& op, Deadline deadline) -> std::optional<decltype(op.GetResults())> {
    auto left = std::chrono::duration_cast<std::chrono::milliseconds>(deadline - std::chrono::steady_clock::now());
    if (left.count() <= 0 || op.wait_for(left) != Foundation::AsyncStatus::Completed) {
        op.Cancel();
        return std::nullopt;
    }
    return op.GetResults();
}

}  // namespace

struct BluetoothSource::Impl {
    explicit Impl(BluetoothSource& owner) : self(owner) {}

    BluetoothSource& self;
    std::mutex mutex;

    struct WatcherEntry {
        Enum::DeviceWatcher watcher{nullptr};
        winrt::event_token added{}, updated{}, removed{};
    };
    std::vector<WatcherEntry> watchers;
    std::set<std::string> known;

    struct GattState {
        Ble::BluetoothLEDevice device{nullptr};
        Gatt::GattCharacteristic subscribed{nullptr};
    };
    std::map<std::string, GattState> gatt;

    void OnAdded(const Enum::DeviceInformation& info);
    void OnUpdated(const Enum::DeviceInformationUpdate& update);
    void OnRemoved(const Enum::DeviceInformationUpdate& update);
    std::optional<int> ReadGatt(const std::string& id, Deadline deadline);
    void SubscribeIfNeeded(const std::string& id, const Gatt::GattCharacteristic& characteristic, Deadline deadline);
};

BluetoothSource::BluetoothSource(Post post) : post_(std::move(post)), impl_(std::make_unique<Impl>(*this)) {}

BluetoothSource::~BluetoothSource() { Stop(); }

void BluetoothSource::Start() {
    if (!impl_->watchers.empty()) return;

    auto addWatcher = [this](std::wstring_view selector, Enum::DeviceInformationKind kind) {
        auto watcher = Enum::DeviceInformation::CreateWatcher(winrt::hstring(selector), RequiredPropertiesView(), kind);
        Impl::WatcherEntry entry;
        entry.watcher = watcher;
        entry.added = watcher.Added([this](Enum::DeviceWatcher const&, Enum::DeviceInformation const& info) {
            impl_->OnAdded(info);
        });
        entry.updated = watcher.Updated([this](Enum::DeviceWatcher const&, Enum::DeviceInformationUpdate const& update) {
            impl_->OnUpdated(update);
        });
        entry.removed = watcher.Removed([this](Enum::DeviceWatcher const&, Enum::DeviceInformationUpdate const& update) {
            impl_->OnRemoved(update);
        });
        impl_->watchers.push_back(entry);
        watcher.Start();
    };

    // BLE association endpoints, then classic paired devices (as the C# BluetoothManager does)
    addWatcher(kBleAepSelector, Enum::DeviceInformationKind::AssociationEndpoint);
    addWatcher(Ble::BluetoothDevice::GetDeviceSelectorFromPairingState(true), Enum::DeviceInformationKind::Device);
}

void BluetoothSource::Stop() {
    for (auto& entry : impl_->watchers) {
        entry.watcher.Added(entry.added);
        entry.watcher.Updated(entry.updated);
        entry.watcher.Removed(entry.removed);
        auto status = entry.watcher.Status();
        if (status == Enum::DeviceWatcherStatus::Started || status == Enum::DeviceWatcherStatus::EnumerationCompleted) {
            entry.watcher.Stop();
        }
    }
    impl_->watchers.clear();
}

void BluetoothSource::Impl::OnAdded(const Enum::DeviceInformation& info) {
    DeviceInfo d;
    d.id = Utf8(info.Id());
    std::string name = Utf8(info.Name());
    d.name = name.empty() ? "Dispositivo Bluetooth" : name;
    d.type = ClassifyDeviceType(d.name);
    d.isConnected = ExtractIsConnected(info.Properties()).value_or(false);
    if (auto level = ExtractBatteryLevel(info.Properties())) {
        d.batteryLevel = level;
        d.hasBatteryInfo = true;
        d.batterySource = "Windows PnP";
        d.lastUpdated = Clock::now();
    }
    {
        std::lock_guard lock(mutex);
        known.insert(d.id);
    }
    self.post_([this, d = std::move(d)]() mutable {
        if (self.discovered_) self.discovered_(std::move(d));
    });
}

void BluetoothSource::Impl::OnUpdated(const Enum::DeviceInformationUpdate& update) {
    std::string id = Utf8(update.Id());
    {
        std::lock_guard lock(mutex);
        if (!known.count(id)) return;
    }

    std::optional<bool> connected = ExtractIsConnected(update.Properties());
    std::optional<BatteryReading> reading;
    if (auto level = ExtractBatteryLevel(update.Properties())) {
        reading = BatteryReading{*level, "Windows PnP"};
    }
    if (!connected && !reading) return;

    self.post_([this, id, connected, reading]() {
        if (self.updated_) self.updated_(id, connected, reading);
    });
}

void BluetoothSource::Impl::OnRemoved(const Enum::DeviceInformationUpdate& update) {
    std::string id = Utf8(update.Id());
    {
        std::lock_guard lock(mutex);
        if (known.erase(id) == 0) return;
    }
    self.post_([this, id]() {
        if (self.removed_) self.removed_(id);
    });
}

std::optional<BatteryReading> BluetoothSource::ReadBattery(const std::string& id, std::chrono::milliseconds timeout) {
    winrt::init_apartment(winrt::apartment_type::multi_threaded);
    const winrt::hstring wid = winrt::to_hstring(id);
    const Deadline deadline = std::chrono::steady_clock::now() + timeout;

    // 1. PnP battery property of the device
    try {
        auto info = AwaitUntil(Enum::DeviceInformation::CreateFromIdAsync(wid, RequiredPropertiesView()), deadline);
        if (info && *info) {
            if (auto level = ExtractBatteryLevel(info->Properties())) return BatteryReading{*level, "Windows PnP"};
        }
    } catch (...) {
    }

    // 2. Service node with the same address (classic headsets, BLE keyboards)
    auto address = ExtractClassicAddress(id);
    if (!address) address = ExtractLeAddress(id);
    if (address) {
        try {
            auto nodes = AwaitUntil(Enum::DeviceInformation::FindAllAsync(kBluetoothNodesSelector, RequiredPropertiesView(),
                                                                         Enum::DeviceInformationKind::Device), deadline);
            if (nodes) for (const auto& node : *nodes) {
                std::string nodeId = Utf8(node.Id());
                if (nodeId.rfind("BTHENUM\\", 0) != 0 && nodeId.rfind("BTHLE\\", 0) != 0) continue;
                auto nodeAddress = ExtractServiceNodeAddress(nodeId);
                if (!nodeAddress || *nodeAddress != *address) continue;
                if (auto level = ExtractBatteryLevel(node.Properties())) {
                    return BatteryReading{*level, "Windows PnP (serviço do dispositivo)"};
                }
            }
        } catch (...) {
        }
    }

    // 3. GATT Battery Service
    if (auto level = impl_->ReadGatt(id, deadline)) return BatteryReading{*level, "GATT (0x180F)"};
    return std::nullopt;
}

std::optional<int> BluetoothSource::Impl::ReadGatt(const std::string& id, Deadline deadline) {
    static const winrt::guid kBatteryService{0x0000180F, 0x0000, 0x1000, {0x80, 0x00, 0x00, 0x80, 0x5F, 0x9B, 0x34, 0xFB}};
    static const winrt::guid kBatteryLevel{0x00002A19, 0x0000, 0x1000, {0x80, 0x00, 0x00, 0x80, 0x5F, 0x9B, 0x34, 0xFB}};

    try {
        Ble::BluetoothLEDevice device{nullptr};
        {
            std::lock_guard lock(mutex);
            auto it = gatt.find(id);
            if (it != gatt.end() && it->second.device &&
                it->second.device.ConnectionStatus() == Ble::BluetoothConnectionStatus::Connected) {
                device = it->second.device;
            }
        }
        if (!device) {
            self.Forget(id);  // release a stale connection before opening a new one
            auto found = AwaitUntil(Ble::BluetoothLEDevice::FromIdAsync(winrt::to_hstring(id)), deadline);
            if (!found || !*found) return std::nullopt;
            device = *found;
            std::lock_guard lock(mutex);
            gatt[id].device = device;
        }

        auto services = AwaitUntil(device.GetGattServicesForUuidAsync(kBatteryService, Ble::BluetoothCacheMode::Uncached), deadline);
        if (!services || services->Status() != Gatt::GattCommunicationStatus::Success || services->Services().Size() == 0) {
            return std::nullopt;
        }

        for (const auto& service : services->Services()) {
            auto chars = AwaitUntil(service.GetCharacteristicsForUuidAsync(kBatteryLevel, Ble::BluetoothCacheMode::Uncached), deadline);
            if (!chars || chars->Status() != Gatt::GattCommunicationStatus::Success || chars->Characteristics().Size() == 0) continue;

            auto characteristic = chars->Characteristics().GetAt(0);
            SubscribeIfNeeded(id, characteristic, deadline);

            auto read = AwaitUntil(characteristic.ReadValueAsync(Ble::BluetoothCacheMode::Uncached), deadline);
            if (read && read->Status() == Gatt::GattCommunicationStatus::Success) {
                auto reader = Streams::DataReader::FromBuffer(read->Value());
                return std::clamp(static_cast<int>(reader.ReadByte()), 0, 100);
            }
        }
    } catch (...) {
        // Device asleep or communication error
    }
    return std::nullopt;
}

void BluetoothSource::Impl::SubscribeIfNeeded(const std::string& id, const Gatt::GattCharacteristic& characteristic, Deadline deadline) {
    {
        std::lock_guard lock(mutex);
        if (gatt[id].subscribed) return;
    }
    auto props = characteristic.CharacteristicProperties();
    auto bits = static_cast<uint32_t>(props);
    bool canNotify = (bits & static_cast<uint32_t>(Gatt::GattCharacteristicProperties::Notify)) != 0 ||
                     (bits & static_cast<uint32_t>(Gatt::GattCharacteristicProperties::Indicate)) != 0;
    if (!canNotify) return;

    try {
        auto status = AwaitUntil(characteristic.WriteClientCharacteristicConfigurationDescriptorAsync(
            Gatt::GattClientCharacteristicConfigurationDescriptorValue::Notify), deadline);
        if (!status || *status != Gatt::GattCommunicationStatus::Success) return;

        characteristic.ValueChanged([this, id](const Gatt::GattCharacteristic&, const Gatt::GattValueChangedEventArgs& args) {
            auto reader = Streams::DataReader::FromBuffer(args.CharacteristicValue());
            int level = std::clamp(static_cast<int>(reader.ReadByte()), 0, 100);
            self.post_([this, id, level]() {
                if (self.gattPushed_) self.gattPushed_(id, level);
            });
        });
        std::lock_guard lock(mutex);
        gatt[id].subscribed = characteristic;
    } catch (...) {
    }
}

void BluetoothSource::Forget(const std::string& id) {
    std::lock_guard lock(impl_->mutex);
    auto it = impl_->gatt.find(id);
    if (it == impl_->gatt.end()) return;
    if (it->second.device) it->second.device.Close();
    impl_->gatt.erase(it);
}

std::optional<std::string> BluetoothSource::ExtractClassicAddress(const std::string& id) {
    return AddressAfterPrefix(id, "Bluetooth#Bluetooth");
}

std::optional<std::string> BluetoothSource::ExtractLeAddress(const std::string& id) {
    return AddressAfterPrefix(id, "BluetoothLE#BluetoothLE");
}

std::optional<std::string> BluetoothSource::ExtractServiceNodeAddress(const std::string& nodeId) {
    // "(?:&0&|dev_)([0-9A-F]{12})(?=[_\\]|$)" case-insensitive
    for (size_t i = 0; i < nodeId.size(); ++i) {
        size_t start = 0;
        if (nodeId.compare(i, 3, "&0&") == 0) start = i + 3;
        else if (nodeId.size() - i >= 4 && (nodeId.compare(i, 4, "dev_") == 0 || nodeId.compare(i, 4, "DEV_") == 0)) start = i + 4;
        else continue;

        if (start + 12 > nodeId.size()) continue;
        bool ok = true;
        std::string hex;
        for (size_t k = 0; k < 12 && ok; ++k) {
            ok = IsHex(nodeId[start + k]);
            hex.push_back(static_cast<char>(std::toupper(static_cast<unsigned char>(nodeId[start + k]))));
        }
        size_t end = start + 12;
        ok = ok && (end == nodeId.size() || nodeId[end] == '_' || nodeId[end] == '\\');
        if (ok) return hex;
    }
    return std::nullopt;
}

}  // namespace batto::win
