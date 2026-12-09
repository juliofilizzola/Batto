#pragma once
#include <atomic>
#include <chrono>
#include <cstdint>
#include <map>
#include <mutex>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace batto::lx {

// Fields of a HID_ID line from a hidraw device's uevent file: BUS:VENDOR:PRODUCT, in hex.
struct HidIdentity {
    uint16_t bus = 0;
    uint16_t vendor = 0;
    uint16_t product = 0;
};

std::optional<HidIdentity> ParseHidId(std::string_view value);

// A hidraw node of the Logitech vendor id. devPath is "/dev/hidrawN".
struct HidrawNode {
    std::string devPath;
    uint16_t product = 0;
};

// USB Logitech hidraw nodes (receivers) below sysClassHidraw, normally /sys/class/hidraw, in name order.
// Bluetooth Logitech devices are left out: BlueZ reports them, and their HID++ replies would pass as receiver slots.
// Empty when the folder is missing.
std::vector<HidrawNode> ListLogitechHidraw(const std::string& sysClassHidraw);

struct LogitechSlot {
    std::string id;    // "logitech:<receiver pid, 4 hex digits>:<slot>"
    std::string name;
};

// Finds Logitech devices behind a receiver and reads their battery over HID++ 2.0 on /dev/hidraw*.
// The receiver is opened only while it is being talked to, so Logi Options+ keeps working. I/O is serialised
// with one mutex. Port of LogitechScanner (win/logitech_scanner.h). Call from a worker thread.
class LogitechScanner {
public:
    std::vector<LogitechSlot> Discover();
    std::optional<int> ReadBattery(const std::string& id);

    // Asks a running Discover or ReadBattery to stop between receiver requests. Used when the app quits.
    void RequestStop() { stop_ = true; }

    static bool IsLogitechId(const std::string& id);

private:
    struct SlotInfo {
        int receiverPid = 0;
        unsigned char index = 0;
        std::string name;
        std::optional<unsigned char> batteryFeature;
    };

    std::mutex io_;
    std::map<std::string, SlotInfo> slots_;
    std::map<int, std::string> workingPathByReceiver_;
    std::chrono::steady_clock::time_point lastFullScan_{};
    bool scannedOnce_ = false;
    std::atomic<bool> stop_{false};
};

}  // namespace batto::lx
