#include "batto/notifications.h"

#include <chrono>

namespace batto {

NotificationManager::NotificationManager(const AppSettings& settings, Sink sink)
    : settings_(settings), sink_(std::move(sink)) {}

void NotificationManager::CheckBatteryAlerts(const DeviceInfo& device) {
    if (!device.isConnected || !device.batteryLevel) return;

    int level = *device.batteryLevel;
    const std::string& id = device.id;

    // Charged above 25%: the next drop may alert again
    if (level > 25) {
        alertedLow_.erase(id);
        alertedCritical_.erase(id);
        return;
    }

    if (level < 10 && settings_.notifyCriticalBattery) {
        if (!alertedCritical_[id]) {
            alertedCritical_[id] = true;
            Send({"Bateria Crítica!",
                  std::string(TypeGlyph(device.type)) + " " + device.name + " está com apenas " +
                      std::to_string(level) + "% de bateria.",
                  true});
        }
        return;
    }

    if (level < 20 && settings_.notifyLowBattery) {
        if (!alertedLow_[id]) {
            alertedLow_[id] = true;
            Send({"Bateria Baixa",
                  std::string(TypeGlyph(device.type)) + " " + device.name + " está com " +
                      std::to_string(level) + "% de bateria.",
                  false});
        }
    }
}

void NotificationManager::NotifyConnectionChanged(const DeviceInfo& device, bool isConnected) {
    const auto now = Clock::now();

    // A reconnect within 8 seconds of the last announced change is not announced.
    // A disconnect is always announced, so a short connection never hides a real drop.
    auto it = lastConnection_.find(device.id);
    if (it != lastConnection_.end()) {
        bool sameState = it->second.isConnected == isConnected;
        bool tooSoon = (now - it->second.lastTime) < std::chrono::seconds(8);
        if (sameState) return;
        if (tooSoon && isConnected) {
            it->second.isConnected = true;  // remember the state, keep the time of the last announcement
            return;
        }
    }
    lastConnection_[device.id] = {isConnected, now};

    if (isConnected && settings_.notifyConnected) {
        std::string batteryText = device.batteryLevel ? " (" + std::to_string(*device.batteryLevel) + "%)" : "";
        Send({"Dispositivo Conectado",
              std::string(TypeGlyph(device.type)) + " " + device.name + " foi conectado" + batteryText + ".",
              false});
    } else if (!isConnected && settings_.notifyDisconnected) {
        Send({"Dispositivo Desconectado",
              std::string(TypeGlyph(device.type)) + " " + device.name + " foi desconectado.",
              false});
    }
}

void NotificationManager::Forget(const std::string& id) {
    alertedLow_.erase(id);
    alertedCritical_.erase(id);
    lastConnection_.erase(id);
}

void NotificationManager::Send(NotificationPayload payload) {
    if (sink_) sink_(payload);
}

}  // namespace batto
