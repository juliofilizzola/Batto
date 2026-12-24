#include "batto/monitor.h"

#include "batto/presence.h"

#include <algorithm>

namespace batto {

DeviceMonitor::DeviceMonitor(SettingsStore& store, NotificationManager& notifications)
    : store_(store), notifications_(notifications) {}

void DeviceMonitor::OnDiscovered(DeviceInfo device) {
    ApplyPreferences(device);
    auto it = devices_.find(device.id);
    if (it == devices_.end()) {
        devices_.emplace(device.id, std::move(device));
    } else {
        it->second = std::move(device);
    }
    Changed();
}

void DeviceMonitor::OnUpdated(const std::string& id, std::optional<bool> isConnected,
                              std::optional<BatteryReading> reading) {
    DeviceInfo* d = FindMutable(id);
    if (!d) return;

    bool connectionChanged = false;
    if (isConnected && d->isConnected != *isConnected) {
        d->isConnected = *isConnected;
        connectionChanged = true;
    }
    if (reading) ApplyReading(*d, *reading);

    if (connectionChanged) notifications_.NotifyConnectionChanged(*d, d->isConnected);
    Changed();
}

void DeviceMonitor::OnRemoved(const std::string& id) {
    auto it = devices_.find(id);
    if (it == devices_.end()) return;

    DeviceInfo removed = it->second;
    devices_.erase(it);
    // A device that was already off (unpaired while disconnected) did not just disconnect.
    if (removed.isConnected) notifications_.NotifyConnectionChanged(removed, false);
    notifications_.Forget(id);
    Changed();
}

void DeviceMonitor::ApplyQueryResult(const std::string& id, std::optional<BatteryReading> reading) {
    DeviceInfo* d = FindMutable(id);
    if (!d) return;

    if (reading) {
        ApplyReading(*d, *reading);
    } else if (!d->batteryLevel) {
        // The device answered without battery information
        d->hasBatteryInfo = false;
    }
    Changed();
}

void DeviceMonitor::ApplyLogitechResult(const std::string& id, std::optional<int> level,
                                        std::chrono::steady_clock::time_point now) {
    DeviceInfo* d = FindMutable(id);
    if (!d) return;

    bool connected = IsConsideredConnected(level.has_value(), d->lastUpdated, now);
    if (d->isConnected != connected) {
        d->isConnected = connected;
        notifications_.NotifyConnectionChanged(*d, connected);
    }
    if (level) ApplyReading(*d, {*level, "Logitech HID++"});
    Changed();
}

void DeviceMonitor::SetTrayVisibility(const std::string& id, bool visible) {
    DeviceInfo* d = FindMutable(id);
    if (!d) return;
    d->isTrayVisible = visible;
    store_.Mutable().devicePreferences[id].isVisibleInTray = visible;
    store_.Save();
    Changed();
}

void DeviceMonitor::SetType(const std::string& id, DeviceType type) {
    DeviceInfo* d = FindMutable(id);
    if (!d) return;
    d->type = type;
    store_.Mutable().devicePreferences[id].typeOverride = type;
    store_.Save();
    Changed();
}

void DeviceMonitor::SetPriority(const std::string& id, int priority) {
    DeviceInfo* d = FindMutable(id);
    if (!d) return;
    d->priority = priority;
    store_.Mutable().devicePreferences[id].priority = priority;
    store_.Save();
    Changed();
}

std::vector<const DeviceInfo*> DeviceMonitor::OrderedDevices() const {
    std::vector<const DeviceInfo*> list;
    list.reserve(devices_.size());
    for (const auto& [id, d] : devices_) list.push_back(&d);
    std::stable_sort(list.begin(), list.end(), [](const DeviceInfo* a, const DeviceInfo* b) {
        if (a->priority != b->priority) return a->priority > b->priority;
        if (a->isConnected != b->isConnected) return a->isConnected;
        return a->name < b->name;
    });
    return list;
}

std::vector<const DeviceInfo*> DeviceMonitor::DevicesForTray() const {
    std::vector<const DeviceInfo*> list;
    for (const auto* d : OrderedDevices()) {
        if (d->isTrayVisible && d->isConnected) list.push_back(d);
    }
    // OrderedDevices sorts by name too; the tray orders by priority only, as in earlier versions.
    std::stable_sort(list.begin(), list.end(),
                     [](const DeviceInfo* a, const DeviceInfo* b) { return a->priority > b->priority; });
    return list;
}

const DeviceInfo* DeviceMonitor::Find(const std::string& id) const {
    auto it = devices_.find(id);
    return it == devices_.end() ? nullptr : &it->second;
}

std::vector<std::string> DeviceMonitor::Ids() const {
    std::vector<std::string> ids;
    for (const auto& [id, d] : devices_) ids.push_back(id);
    return ids;
}

DeviceInfo* DeviceMonitor::FindMutable(const std::string& id) {
    auto it = devices_.find(id);
    return it == devices_.end() ? nullptr : &it->second;
}

void DeviceMonitor::ApplyPreferences(DeviceInfo& d) const {
    auto it = store_.Settings().devicePreferences.find(d.id);
    if (it == store_.Settings().devicePreferences.end()) return;
    const DevicePreference& p = it->second;
    d.isTrayVisible = p.isVisibleInTray;
    d.priority = p.priority;
    if (p.typeOverride) d.type = *p.typeOverride;
    if (p.customDisplayName && !p.customDisplayName->empty()) d.name = *p.customDisplayName;
}

void DeviceMonitor::ApplyReading(DeviceInfo& d, const BatteryReading& reading) {
    d.batteryLevel = std::clamp(reading.level, 0, 100);
    d.hasBatteryInfo = true;
    d.batterySource = reading.source;
    d.lastUpdated = Clock::now();
    notifications_.CheckBatteryAlerts(d);
}

}  // namespace batto
